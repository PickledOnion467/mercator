#include <cctype>
#include <map>
#include <optional>
#include "map.hpp"
#include "glm/fwd.hpp"
#include "texture.hpp"
#include "province.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numbers>
#include <string_view>
#include <glm/glm.hpp>
#include <glm/mat3x3.hpp>
#include <unordered_map>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/intersect.hpp>
#include <glm/gtx/polar_coordinates.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/transform.hpp>

#include "stb_image.h"
#include "system_state.hpp"
#include "gui_element_types.hpp"
#include "parsers_declarations.hpp"
#include "math_fns.hpp"
#include "prng.hpp"
#include "demographics.hpp"
#include "nations.hpp"

#include "xac.hpp"
namespace duplicates {
glm::vec2 get_port_location(sys::state& state, dcon::province_id p) {
	auto pt = state.world.province_get_port_to(p);
	if(!pt)
		return glm::vec2{};

	auto adj = state.world.get_province_adjacency_by_province_pair(p, pt);
	assert(adj);
	auto id = adj.index();
	auto& map_data = state.map_state.map_data;
	auto& border = map_data.borders[id];
	auto& vertex = map_data.border_vertices[border.start_index + border.count / 2];
	glm::vec2 map_size = glm::vec2(map_data.size_x, map_data.size_y);

	return vertex.position * map_size;
}

bool is_sea_province(sys::state& state, dcon::province_id prov_id) {
	return prov_id.index() >= state.province_definitions.first_sea_province.index();
}

glm::vec2 get_navy_location(sys::state& state, dcon::province_id prov_id) {
	if(is_sea_province(state, prov_id))
		return state.world.province_get_mid_point(prov_id);
	else
		return get_port_location(state, prov_id);
}

glm::vec2 get_army_location(sys::state& state, dcon::province_id prov_id) {
	return state.world.province_get_mid_point(prov_id);
}
}

namespace map {

// Reads map/positions.txt. Province names are "PROV<original id>", which gives the
// id mapping without any scenario data. Coordinates are only accepted when the
// authored unit points really fall inside their own provinces on this map.
static void load_building_placements(sys::state& state) {
	auto& data = state.map_state.map_data;
	data.building_placements_loaded = true;
	data.building_placements.clear();
	auto map_dir = simple_fs::open_directory(simple_fs::get_root(state.common_fs), NATIVE("map"));
	auto file = simple_fs::open_file(map_dir, NATIVE("positions.txt"));
	if(!file) return;
	auto content = simple_fs::view_contents(*file);
	std::string_view const text(content.data, content.file_size);

	std::unordered_map<int32_t, int32_t> province_of_original;
	for(int32_t i = 0; i < int32_t(state.world.province_size()); ++i) {
		auto name = state.to_string_view(state.world.province_get_name(dcon::province_id(dcon::province_id::value_base_t(i))));
		auto const digit = name.find_first_of("0123456789");
		if(digit == std::string_view::npos) continue;
		province_of_original.emplace(std::atoi(std::string(name.substr(digit)).c_str()), i);
	}

	std::vector<std::string_view> tokens;
	for(size_t i = 0; i < text.size(); ) {
		char const c = text[i];
		if(c == '#') {
			while(i < text.size() && text[i] != '\n') ++i;
		} else if(c == '{' || c == '}' || c == '=') {
			tokens.push_back(text.substr(i++, 1));
		} else if(std::isspace(static_cast<unsigned char>(c))) {
			++i;
		} else {
			auto const start = i;
			while(i < text.size() && text[i] != '{' && text[i] != '}' && text[i] != '=' && text[i] != '#'
				&& !std::isspace(static_cast<unsigned char>(text[i]))) ++i;
			tokens.push_back(text.substr(start, i - start));
		}
	}
	std::vector<display_data::building_placement> placements(state.world.province_size());
	display_data::building_placement* current = nullptr;
	std::string_view section;
	float pending_x = 0.f;
	for(size_t i = 0; i + 2 < tokens.size(); ++i) {
		if(tokens[i + 1] != "=") continue;
		auto const key = tokens[i];
		auto const value = tokens[i + 2];
		auto const number = [&]() { return std::strtof(std::string(value).c_str(), nullptr); };
		// The file's braces are not balanced, so a numeric key alone starts a province.
		if(key.find_first_not_of("0123456789") == std::string_view::npos) {
			auto const it = province_of_original.find(std::atoi(std::string(key).c_str()));
			current = it != province_of_original.end() ? &placements[size_t(it->second)] : nullptr;
			section = {};
		} else if(value == "{") {
			section = key;
		} else if(!current) {
			continue;
		} else if(key == "x") {
			pending_x = number();
		} else if(key == "y") {
			glm::vec2 const point(pending_x, number());
			if(section == "unit") current->unit = point;
			else if(section == "city") current->city = point;
			else if(section == "fort") current->fort = point;
			else if(section == "naval_base") current->naval_base = point;
			else if(section == "railroad") current->railroad = point;
			else if(section == "factory") current->factory = point;
		} else if(key == "fort") {
			current->fort_rotation = number();
		} else if(key == "naval_base") {
			current->naval_base_rotation = number();
		} else if(key == "railroad") {
			current->railroad_rotation = number();
		}
	}
	// The standard import adds water at the poles: the original height is padded
	// by 30%, three fifths of it below the original rows.
	auto const original_height = int32_t(std::lround(double(data.size_y) / 1.3));
	for(int32_t const offset : { ((int32_t(data.size_y) - original_height) * 3) / 5, 0 }) {
		int32_t total = 0;
		int32_t inside = 0;
		for(size_t i = 0; i < placements.size(); ++i) {
			if(!placements[i].unit) continue;
			++total;
			auto const x = int32_t(placements[i].unit->x);
			auto const y = int32_t(placements[i].unit->y) + offset;
			if(x < 0 || y < 0 || x >= int32_t(data.size_x) || y >= int32_t(data.size_y)) continue;
			if(data.province_id_map[size_t(y) * data.size_x + size_t(x)] == province::to_map_id(dcon::province_id(dcon::province_id::value_base_t(i)))) ++inside;
		}
		if(std::getenv("ALICE_AVATAR_DIAGNOSTICS")) {
			auto const diagnostic_path = std::getenv("ALICE_AVATAR_DIAGNOSTIC_FILE");
			std::ofstream diagnostic(diagnostic_path && *diagnostic_path ? diagnostic_path : "Alice-Avatar-Diagnostic.log", std::ios::app);
			diagnostic << "building_positions offset=" << offset << " inside=" << inside << " of=" << total << '\n';
		}
		if(total == 0 || inside * 10 < total * 8) continue;
		for(auto& placement : placements)
			for(auto* point : { &placement.unit, &placement.city, &placement.fort, &placement.naval_base, &placement.railroad, &placement.factory })
				if(*point) (*point)->y += float(offset);
		data.building_placements = std::move(placements);
		return;
	}
}

void display_data::update_borders(sys::state& state) {

}

void add_nation_visible_provinces(sys::state& state, std::vector<dcon::province_id>& list, dcon::nation_id n) {
	for(auto pc : state.world.nation_get_province_control_as_nation(n))
		list.push_back(pc.get_province());
	for(auto ac : state.world.nation_get_army_control_as_controller(n))
		list.push_back(ac.get_army().get_location_from_army_location());
	for(auto nc : state.world.nation_get_navy_control_as_controller(n))
		list.push_back(nc.get_navy().get_location_from_navy_location());
}

void display_data::update_fog_of_war(sys::state& state) {
	std::vector<dcon::province_id> direct_provinces;
	add_nation_visible_provinces(state, direct_provinces, state.local_player_nation);
	for(auto urel : state.world.nation_get_overlord_as_ruler(state.local_player_nation))
		add_nation_visible_provinces(state, direct_provinces, urel.get_subject());
	for(auto rel : state.world.nation_get_diplomatic_relation(state.local_player_nation)) {
		if(rel.get_are_allied()) {
			auto n = rel.get_related_nations(0) == state.local_player_nation ? rel.get_related_nations(1) : rel.get_related_nations(0);
			add_nation_visible_provinces(state, direct_provinces, n);
			for(auto urel : state.world.nation_get_overlord_as_ruler(n))
				add_nation_visible_provinces(state, direct_provinces, urel.get_subject());
		}
	}

	// update fog of war too
	std::vector<uint32_t> province_fows(state.world.province_size() + 1, 0xFFFFFFFF);
	// The country-selection frontend is a lobby preview, not an in-game view.
	// Keep its map fully revealed without changing the player's saved FOW option.
	auto const country_selection_preview = state.ui_state.startup_frontend
		&& state.ui_state.startup_frontend->is_visible();
	bool const observing = state.local_player_nation && state.local_player_nation == state.world.national_identity_get_nation_from_identity_holder(state.national_definitions.rebel_id);
	if(!country_selection_preview && !observing && (state.user_settings.fow_enabled || state.network_mode != sys::network_mode_type::single_player)) {
		state.map_state.visible_provinces.clear();
		state.map_state.visible_provinces.resize(state.world.province_size() + 1, false);
		for(auto p : direct_provinces) {
			if(bool(p)) {
				state.map_state.visible_provinces[province::to_map_id(p)] = true;
				for(auto c : state.world.province_get_province_adjacency(p)) {
					auto pc = c.get_connected_provinces(0) == p ? c.get_connected_provinces(1) : c.get_connected_provinces(0);
					if(bool(pc)) {
						state.map_state.visible_provinces[province::to_map_id(pc)] = true;
					}
				}
			}
		}
		for(auto p : state.world.in_province)
			province_fows[province::to_map_id(p)] = uint32_t(state.map_state.visible_provinces[province::to_map_id(p)] ? 0xFFFFFFFF : 0x7B7B7B7B);
		gen_prov_color_texture(textures[texture_province_fow], province_fows);
	} else {
		state.map_state.visible_provinces.clear();
		state.map_state.visible_provinces.resize(state.world.province_size() + 1, true);
		gen_prov_color_texture(textures[texture_province_fow], province_fows);
	}
}

void create_textured_line_vbo(GLuint vbo, std::vector<textured_line_vertex>& data) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	if(!data.empty())
		glBufferData(GL_ARRAY_BUFFER, sizeof(textured_line_vertex) * data.size(), data.data(), GL_STATIC_DRAW);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(textured_line_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex, position_));
	// Set up vertex attribute format for the normal direction
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex, normal_direction_));
	// Set up vertex attribute format for the direction
	glVertexAttribFormat(2, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex, texture_coordinate_));
	// Set up vertex attribute format for the texture coordinates
	glVertexAttribFormat(3, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex, distance_));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glEnableVertexAttribArray(3);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glVertexAttribBinding(3, 0);
}

void create_textured_line_vbo(GLuint vbo, std::vector<textured_line_with_width_vertex>& data) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	if(!data.empty())
		glBufferData(GL_ARRAY_BUFFER, sizeof(textured_line_with_width_vertex) * data.size(), data.data(), GL_STATIC_DRAW);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(textured_line_with_width_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_with_width_vertex, position_));
	// Set up vertex attribute format for the normal direction
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_with_width_vertex, normal_direction_));
	// Set up vertex attribute format for the direction
	glVertexAttribFormat(2, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_with_width_vertex, texture_coordinate_));
	// Set up vertex attribute format for the texture coordinates
	glVertexAttribFormat(3, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_with_width_vertex, distance_));
	// Set up vertex attribute format for the width
	glVertexAttribFormat(4, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_with_width_vertex, width_));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glEnableVertexAttribArray(3);
	glEnableVertexAttribArray(4);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glVertexAttribBinding(3, 0);
	glVertexAttribBinding(4, 0);
}

void create_textured_line_b_vbo(GLuint vbo, std::vector<textured_line_vertex_b>& data) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	if(!data.empty())
		glBufferData(GL_ARRAY_BUFFER, sizeof(textured_line_vertex_b) * data.size(), data.data(), GL_STATIC_DRAW);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(textured_line_vertex_b));
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex_b, position));
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex_b, previous_point));
	glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex_b, next_point));
	glVertexAttribFormat(3, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex_b, texture_coordinate));
	glVertexAttribFormat(4, 1, GL_FLOAT, GL_FALSE, offsetof(textured_line_vertex_b, distance));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glEnableVertexAttribArray(3);
	glEnableVertexAttribArray(4);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glVertexAttribBinding(3, 0);
	glVertexAttribBinding(4, 0);
}

void create_unit_arrow_vbo(GLuint vbo, std::vector<curved_line_vertex>& data) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	if(!data.empty())
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * data.size(), data.data(), GL_STATIC_DRAW);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(curved_line_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(curved_line_vertex, position_));
	// Set up vertex attribute format for the normal direction
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(curved_line_vertex, normal_direction_));
	// Set up vertex attribute format for the direction
	glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(curved_line_vertex, direction_));
	// Set up vertex attribute format for the texture coordinates
	glVertexAttribFormat(3, 2, GL_FLOAT, GL_FALSE, offsetof(curved_line_vertex, texture_coord_));
	// Set up vertex attribute format for the type
	glVertexAttribFormat(4, 1, GL_FLOAT, GL_FALSE, offsetof(curved_line_vertex, type_));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glEnableVertexAttribArray(3);
	glEnableVertexAttribArray(4);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glVertexAttribBinding(3, 0);
	glVertexAttribBinding(4, 0);
}

void create_text_line_vbo(GLuint vbo) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(text_line_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(text_line_vertex, position_));
	// Set up vertex attribute format for the normal direction
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(text_line_vertex, normal_direction_));
	// Set up vertex attribute format for the direction
	glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(text_line_vertex, direction_));
	// Set up vertex attribute format for the texture coordinates
	glVertexAttribFormat(3, 3, GL_FLOAT, GL_FALSE, offsetof(text_line_vertex, texture_coord_));
	glVertexAttribFormat(4, 1, GL_FLOAT, GL_FALSE, offsetof(text_line_vertex, thickness_));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glEnableVertexAttribArray(3);
	glEnableVertexAttribArray(4);
	glEnableVertexAttribArray(5);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glVertexAttribBinding(3, 0);
	glVertexAttribBinding(4, 0);
	glVertexAttribBinding(5, 0);
}

void create_drag_box_vbo(GLuint vbo) {
	// Create and populate the border VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo, 0, sizeof(screen_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(screen_vertex, position_));
	glEnableVertexAttribArray(0);
	glVertexAttribBinding(0, 0);
}

void display_data::create_border_ogl_objects() {
	// TODO: remove unused function
}

void display_data::create_meshes() {
	std::vector<map_vertex> land_vertices;

	auto add_vertex = [map_size = glm::vec2(float(size_x), float(size_y))](std::vector<map_vertex>& vertices, glm::vec2 pos0) {
		vertices.emplace_back(pos0.x, pos0.y);
	};

	glm::vec2 last_pos(0, 0);
	glm::vec2 pos(0, 0);
	glm::vec2 map_size(size_x, size_y);
	glm::ivec2 sections(200, 200);
	for(int y = 0; y <= sections.y; y++) {
		pos.y = float(y) / float(sections.y);
		for(int x = 0; x <= sections.x; x++) {
			pos.x = float(x) / float(sections.x);
			add_vertex(land_vertices, pos);
		}
	}

	map_indices.clear();
	for(int y = 0; y < sections.y; y++) {
		auto top_row_start = y * (sections.x + 1);
		auto bottom_row_start = (y + 1) * (sections.x + 1);
		map_indices.push_back(uint16_t(bottom_row_start + 0));
		map_indices.push_back(uint16_t(top_row_start + 0));
		for(int x = 0; x < sections.x; x++) {
			map_indices.push_back(uint16_t(bottom_row_start + 1 + x));
			map_indices.push_back(uint16_t(top_row_start + 1 + x));
		}
		map_indices.push_back(std::numeric_limits<uint16_t>::max());
	}

	land_vertex_count = ((uint32_t)land_vertices.size());

	// Fill and bind the VAO
	glBindVertexArray(vao_array[vo_land]);
	// Create and populate the VBO
	glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_land]);
	glBufferData(GL_ARRAY_BUFFER, sizeof(map_vertex) * land_vertices.size(), land_vertices.data(), GL_STATIC_DRAW);
	// Bind the VBO to 0 of the VAO
	glBindVertexBuffer(0, vbo_array[vo_land], 0, sizeof(map_vertex));
	// Set up vertex attribute format for the position
	glVertexAttribFormat(0, 2, GL_FLOAT, GL_FALSE, offsetof(map_vertex, position_));
	glEnableVertexAttribArray(0);
	glVertexAttribBinding(0, 0);

	// Fill and bind the VAOs and VBOs
	glBindVertexArray(vao_array[vo_border]);
	create_textured_line_b_vbo(vbo_array[vo_border], border_vertices);
	glBindVertexArray(vao_array[vo_river]);
	create_textured_line_vbo(vbo_array[vo_river], river_vertices);
	glBindVertexArray(vao_array[vo_railroad]);
	create_textured_line_vbo(vbo_array[vo_railroad], railroad_vertices);
	glBindVertexArray(vao_array[vo_coastal]);
	create_textured_line_b_vbo(vbo_array[vo_coastal], coastal_vertices);
	glBindVertexArray(vao_array[vo_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_unit_arrow], unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_attack_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_attack_unit_arrow], attack_unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_retreat_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_retreat_unit_arrow], retreat_unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_strategy_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_strategy_unit_arrow], strategy_unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_objective_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_objective_unit_arrow], objective_unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_other_objective_unit_arrow]);
	create_unit_arrow_vbo(vbo_array[vo_other_objective_unit_arrow], other_objective_unit_arrow_vertices);
	glBindVertexArray(vao_array[vo_text_line]);
	create_text_line_vbo(vbo_array[vo_text_line]);
	glBindVertexArray(vao_array[vo_province_text_line]);
	create_text_line_vbo(vbo_array[vo_province_text_line]);
	glBindVertexArray(vao_array[vo_drag_box]);
	create_drag_box_vbo(vbo_array[vo_drag_box]);
	glBindVertexArray(0);
}

display_data::~display_data() {
	/* We don't need to check against 0, since the delete functions already do that for us */
	if(textures[0])
		glDeleteTextures(texture_count, textures);
	if(texture_arrays[0])
		glDeleteTextures(texture_count, texture_arrays);
#if 0
	if(static_mesh_textures[0])
		glDeleteTextures(max_static_meshes, static_mesh_textures);
#endif
	if(vao_array[0])
		glDeleteVertexArrays(vo_count, vao_array);
	if(vbo_array[0])
		glDeleteBuffers(vo_count, vbo_array);

	/* Flags shader for deletion, but doesn't delete them until they're no longer in the rendering context */
	for(const auto shader : shaders) {
		if(shader)
			glDeleteProgram(shader);
	}
}

std::optional<simple_fs::file> try_load_shader(simple_fs::directory& root, native_string_view name) {
	auto shader = simple_fs::open_file(root, name);
	if(!bool(shader))
		ogl::notify_user_of_fatal_opengl_error("Unable to open a necessary shader file");
	return shader;
}

GLuint create_program(simple_fs::file& vshader_file, simple_fs::file& fshader_file) {
	auto vshader_content = simple_fs::view_contents(vshader_file);
	auto vshader_string = std::string_view(vshader_content.data, vshader_content.file_size);
	auto fshader_content = simple_fs::view_contents(fshader_file);
	auto fshader_string = std::string_view(fshader_content.data, fshader_content.file_size);
	return ogl::create_program(vshader_string, fshader_string);
}

void display_data::load_shaders(simple_fs::directory& root) {
	// Map shaders
	auto map_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/map_v.glsl"));
	auto map_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/map_f.glsl"));
	auto screen_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/screen_v.glsl"));
	auto white_color_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/white_color_f.glsl"));

	// Line shaders
	auto line_unit_arrow_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/line_unit_arrow_v.glsl"));
	auto line_unit_arrow_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/line_unit_arrow_f.glsl"));

	auto text_line_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/text_line_v.glsl"));
	auto text_line_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/text_line_f.glsl"));

	auto tline_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_v.glsl"));
	auto tline_width_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_variable_width_v.glsl"));
	auto tline_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_f.glsl"));
	auto river_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_river_f.glsl"));

	auto tlineb_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_b_v.glsl"));
	auto tlineb_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/textured_line_b_f.glsl"));

	auto model3d_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/model3d_v.glsl"));
	auto model3d_skinned_vshader = try_load_shader(root, NATIVE("assets/shaders/glsl/model3d_skinned_v.glsl"));
	auto model3d_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/model3d_f.glsl"));
	auto model3d_skinned_fshader = try_load_shader(root, NATIVE("assets/shaders/glsl/model3d_skinned_f.glsl"));

	shaders[shader_terrain] = create_program(*map_vshader, *map_fshader);
	shaders[shader_textured_line] = create_program(*tline_vshader, *tline_fshader);
	shaders[shader_textured_line_with_variable_width] = create_program(*tline_width_vshader, *river_fshader);
	shaders[shader_railroad_line] = create_program(*tline_vshader, *tlineb_fshader);
	shaders[shader_borders] = create_program(*tlineb_vshader, *tlineb_fshader);
	shaders[shader_line_unit_arrow] = create_program(*line_unit_arrow_vshader, *line_unit_arrow_fshader);
	shaders[shader_text_line] = create_program(*text_line_vshader, *text_line_fshader);
	shaders[shader_drag_box] = create_program(*screen_vshader, *white_color_fshader);
	shaders[shader_map_standing_object] = create_program(*model3d_vshader, *model3d_fshader);
	shaders[shader_map_skinned_infantry] = create_program(*model3d_skinned_vshader, *model3d_skinned_fshader);
	glUseProgram(shaders[shader_map_skinned_infantry]);
	glUniform1i(glGetUniformLocation(shaders[shader_map_skinned_infantry], "fold_normals"), 1);
	glUseProgram(0);

	for(uint32_t i = 0; i < shader_count; i++) {
		if(shaders[i] == 0)
			continue;
		shader_uniforms[i][uniform_provinces_texture_sampler] = glGetUniformLocation(shaders[i], "provinces_texture_sampler");
		shader_uniforms[i][uniform_provinces_sea_mask] = glGetUniformLocation(shaders[i], "provinces_sea_mask");
		shader_uniforms[i][uniform_offset] = glGetUniformLocation(shaders[i], "offset");
		shader_uniforms[i][uniform_aspect_ratio] = glGetUniformLocation(shaders[i], "aspect_ratio");
		shader_uniforms[i][uniform_zoom] = glGetUniformLocation(shaders[i], "zoom");
		shader_uniforms[i][uniform_map_size] = glGetUniformLocation(shaders[i], "map_size");
		shader_uniforms[i][uniform_rotation] = glGetUniformLocation(shaders[i], "rotation");
		shader_uniforms[i][uniform_gamma] = glGetUniformLocation(shaders[i], "gamma");
		shader_uniforms[i][uniform_subroutines_index] = glGetUniformLocation(shaders[i], "subroutines_index");
		shader_uniforms[i][uniform_time] = glGetUniformLocation(shaders[i], "time");
		shader_uniforms[i][uniform_terrain_texture_sampler] = glGetUniformLocation(shaders[i], "terrain_texture_sampler");
		shader_uniforms[i][uniform_terrainsheet_texture_sampler] = glGetUniformLocation(shaders[i], "terrainsheet_texture_sampler");
		shader_uniforms[i][uniform_water_normal] = glGetUniformLocation(shaders[i], "water_normal");
		shader_uniforms[i][uniform_colormap_water] = glGetUniformLocation(shaders[i], "colormap_water");
		shader_uniforms[i][uniform_colormap_terrain] = glGetUniformLocation(shaders[i], "colormap_terrain");
		shader_uniforms[i][uniform_overlay] = glGetUniformLocation(shaders[i], "overlay");
		shader_uniforms[i][uniform_province_color] = glGetUniformLocation(shaders[i], "province_color");
		shader_uniforms[i][uniform_colormap_political] = glGetUniformLocation(shaders[i], "colormap_political");
		shader_uniforms[i][uniform_province_highlight] = glGetUniformLocation(shaders[i], "province_highlight");
		shader_uniforms[i][uniform_stripes_texture] = glGetUniformLocation(shaders[i], "stripes_texture");
		shader_uniforms[i][uniform_province_fow] = glGetUniformLocation(shaders[i], "province_fow");
		shader_uniforms[i][uniform_diag_border_identifier] = glGetUniformLocation(shaders[i], "diag_border_identifier");
		shader_uniforms[i][uniform_subroutines_index_2] = glGetUniformLocation(shaders[i], "subroutines_index_2");
		shader_uniforms[i][uniform_line_texture] = glGetUniformLocation(shaders[i], "line_texture");
		shader_uniforms[i][uniform_texture_sampler] = glGetUniformLocation(shaders[i], "texture_sampler");
		shader_uniforms[i][uniform_opaque] = glGetUniformLocation(shaders[i], "opaque");
		shader_uniforms[i][uniform_is_black] = glGetUniformLocation(shaders[i], "is_black");
		shader_uniforms[i][uniform_border_width] = glGetUniformLocation(shaders[i], "border_width");
		shader_uniforms[i][uniform_unit_arrow] = glGetUniformLocation(shaders[i], "unit_arrow");
		shader_uniforms[i][uniform_model_offset] = glGetUniformLocation(shaders[i], "model_offset");
		shader_uniforms[i][uniform_target_facing] = glGetUniformLocation(shaders[i], "target_facing");
		shader_uniforms[i][uniform_target_topview_fixup] = glGetUniformLocation(shaders[i], "target_topview_fixup");
		shader_uniforms[i][uniform_political_zoom_blend] = glGetUniformLocation(shaders[i], "political_zoom_blend");
		shader_uniforms[i][uniform_bone_palette] = glGetUniformLocation(shaders[i], "bone_palette");
		shader_uniforms[i][uniform_skinning_debug_mode] = glGetUniformLocation(shaders[i], "skinning_debug_mode");
		shader_uniforms[i][uniform_width] = glGetUniformLocation(shaders[i], "width");
	}
}

void display_data::render(sys::state& state, glm::vec2 screen_size, glm::vec2 offset, float zoom, map_view map_view_mode, map_mode::mode active_map_mode, glm::mat3 globe_rotation, float time_counter) {
	glEnable(GL_CULL_FACE);
	glCullFace(GL_BACK);

	if(ogl::msaa_enabled(state)) {
		glBindFramebuffer(GL_FRAMEBUFFER, state.open_gl.msaa_framebuffer);
		glClearColor(1.f, 1.f, 1.f, 0.f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	}

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, textures[texture_provinces]);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, textures[texture_terrain]);
	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D_ARRAY, texture_arrays[texture_array_terrainsheet]);
	glActiveTexture(GL_TEXTURE4);
	glBindTexture(GL_TEXTURE_2D, textures[texture_water_normal]);
	glActiveTexture(GL_TEXTURE5);
	glBindTexture(GL_TEXTURE_2D, textures[texture_colormap_water]);
	glActiveTexture(GL_TEXTURE6);
	glBindTexture(GL_TEXTURE_2D, textures[texture_colormap_terrain]);
	glActiveTexture(GL_TEXTURE7);
	glBindTexture(GL_TEXTURE_2D, textures[texture_overlay]);
	glActiveTexture(GL_TEXTURE8);
	glBindTexture(GL_TEXTURE_2D_ARRAY, texture_arrays[texture_array_province_color]);
	glActiveTexture(GL_TEXTURE9);
	glBindTexture(GL_TEXTURE_2D, textures[texture_colormap_political]);
	glActiveTexture(GL_TEXTURE10);
	glBindTexture(GL_TEXTURE_2D, textures[texture_province_highlight]);
	glActiveTexture(GL_TEXTURE11);
	glBindTexture(GL_TEXTURE_2D, textures[texture_stripes]);
	glActiveTexture(GL_TEXTURE13);
	glBindTexture(GL_TEXTURE_2D, textures[texture_province_fow]);
	glActiveTexture(GL_TEXTURE14);
	glBindTexture(GL_TEXTURE_2D, textures[texture_river_body]);
	glActiveTexture(GL_TEXTURE15);
	glBindTexture(GL_TEXTURE_2D, textures[texture_diag_border_identifier]);

	// Load general shader stuff, used by both land and borders
	auto load_shader = [&](GLuint program) {
		glUseProgram(shaders[program]);
		glUniform2f(shader_uniforms[program][uniform_offset], offset.x + 0.f, offset.y);
		glUniform1f(shader_uniforms[program][uniform_aspect_ratio], screen_size.x / screen_size.y);
		glUniform1f(shader_uniforms[program][uniform_zoom], zoom);
		glUniform2f(shader_uniforms[program][uniform_map_size], GLfloat(size_x), GLfloat(size_y));
		glUniformMatrix3fv(shader_uniforms[program][uniform_rotation], 1, GL_FALSE, glm::value_ptr(glm::mat3(globe_rotation)));
		glUniform1f(shader_uniforms[program][uniform_gamma], state.user_settings.gamma);
		glUniform1ui(shader_uniforms[program][uniform_subroutines_index], GLuint(map_view_mode));
		glUniform1f(shader_uniforms[program][uniform_time], time_counter);
	};

	glEnable(GL_PRIMITIVE_RESTART);
	//glDisable(GL_CULL_FACE);
	glPrimitiveRestartIndex(std::numeric_limits<uint16_t>::max());

	load_shader(shader_terrain);
	glUniform1i(shader_uniforms[shader_terrain][uniform_provinces_texture_sampler], 0);
	glUniform1i(shader_uniforms[shader_terrain][uniform_terrain_texture_sampler], 1);
	//glUniform1i(shader_uniforms[shader_terrain][uniform_unused_texture_2], 2);
	glUniform1i(shader_uniforms[shader_terrain][uniform_terrainsheet_texture_sampler], 3);
	glUniform1i(shader_uniforms[shader_terrain][uniform_water_normal], 4);
	glUniform1i(shader_uniforms[shader_terrain][uniform_colormap_water], 5);
	glUniform1i(shader_uniforms[shader_terrain][uniform_colormap_terrain], 6);
	glUniform1i(shader_uniforms[shader_terrain][uniform_overlay], 7);
	glUniform1i(shader_uniforms[shader_terrain][uniform_province_color], 8);
	glUniform1i(shader_uniforms[shader_terrain][uniform_colormap_political], 9);
	glUniform1i(shader_uniforms[shader_terrain][uniform_province_highlight], 10);
	glUniform1i(shader_uniforms[shader_terrain][uniform_stripes_texture], 11);
	//glUniform1i(shader_uniforms[shader_terrain][uniform_unused_texture_12], 12);
	glUniform1i(shader_uniforms[shader_terrain][uniform_province_fow], 13);
	//glUniform1i(shader_uniforms[shader_terrain][uniform_unused_texture_14], 14);
	glUniform1i(shader_uniforms[shader_terrain][uniform_diag_border_identifier], 15);
	{ // Land specific shader uniform
		// Cross-fade the two political map representations around the old hard
		// cutoff.  This prevents terrain detail and the overlay from popping.
		float const transition_min = map::zoom_close * 0.85f;
		float const transition_max = map::zoom_close * 1.15f;
		float blend = std::clamp((zoom - transition_min) / (transition_max - transition_min), 0.f, 1.f);
		blend = blend * blend * (3.f - 2.f * blend); // smoothstep
		glUniform1f(shader_uniforms[shader_terrain][uniform_political_zoom_blend], blend);
		GLuint fragment_subroutines = 0;
		if(active_map_mode == map_mode::mode::terrain)
			fragment_subroutines = 0; // get_land_terrain/get_water_terrain()
		else
			fragment_subroutines = 1; // blended political close/far paths
		glUniform1ui(shader_uniforms[shader_terrain][uniform_subroutines_index_2], fragment_subroutines);
	}
	glBindVertexArray(vao_array[vo_land]);
	glDrawElements(GL_TRIANGLE_STRIP, GLsizei(map_indices.size() - 1), GL_UNSIGNED_SHORT, map_indices.data());

	//glDrawArrays(GL_TRIANGLES, 0, land_vertex_count);
	glDisable(GL_PRIMITIVE_RESTART);
	//glEnable(GL_CULL_FACE);
	// Draw the rivers
	if(state.user_settings.rivers_enabled) {
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textures[texture_river_body]);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, textures[texture_colormap_water]);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, textures[texture_sea_mask]);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, textures[texture_provinces]);


		load_shader(shader_textured_line_with_variable_width);
		glUniform1i(shader_uniforms[shader_textured_line_with_variable_width][uniform_line_texture], 0);
		glUniform1i(shader_uniforms[shader_textured_line_with_variable_width][uniform_colormap_water], 1);
		glUniform1i(shader_uniforms[shader_textured_line_with_variable_width][uniform_provinces_sea_mask], 2);
		glUniform1i(shader_uniforms[shader_textured_line_with_variable_width][uniform_provinces_texture_sampler], 3);

		glBindVertexArray(vao_array[vo_river]);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_river]);
		glMultiDrawArrays(GL_TRIANGLE_STRIP, river_starts.data(), river_counts.data(), GLsizei(river_starts.size()));
	}

	// Draw the railroads
	if(zoom > map::zoom_close && !railroad_vertices.empty()) {
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textures[texture_railroad]);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, textures[texture_colormap_water]);

		load_shader(shader_railroad_line);
		glUniform1i(shader_uniforms[shader_railroad_line][uniform_line_texture], 0);
		glUniform1i(shader_uniforms[shader_railroad_line][uniform_colormap_water], 1);
		glUniform1f(shader_uniforms[shader_railroad_line][uniform_width], 0.0001f);
		glUniform1f(shader_uniforms[shader_railroad_line][uniform_time], 0.f);

		glBindVertexArray(vao_array[vo_railroad]);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_railroad]);
		glMultiDrawArrays(GL_TRIANGLE_STRIP, railroad_starts.data(), railroad_counts.data(), GLsizei(railroad_starts.size()));
	}

	// Default border parameters
	constexpr float border_type_national = 0.f;
	constexpr float border_type_provincial = 1.f;
	constexpr float border_type_regional = 2.f;
	constexpr float border_type_coastal = 3.f;

	// NORMAL BORDERS
	load_shader(shader_borders);
	glUniform1i(shader_uniforms[shader_borders][uniform_provinces_texture_sampler], 0);
	glUniform1i(shader_uniforms[shader_borders][uniform_province_fow], 1);
	glUniform1i(shader_uniforms[shader_borders][uniform_line_texture], 2);

	glBindVertexArray(vao_array[vo_border]);
	glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_border]);

	//glMultiDrawArrays(GL_TRIANGLE_STRIP, coastal_starts.data(), coastal_counts.data(), GLsizei(coastal_starts.size()));

	// impassible borders
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, textures[texture_provinces]);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, textures[texture_province_fow]);
	if(zoom > map::zoom_close) {
		if(zoom > map::zoom_very_close) { // Render province borders
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0001f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_prov_border]);

			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::impassible_bit | province::border::national_bit | province::border::state_bit)) == 0) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
		{ // Render state borders
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0002f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_state_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::impassible_bit | province::border::national_bit | province::border::state_bit)) == province::border::state_bit) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
		{
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.00085f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_imp_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::impassible_bit)) == province::border::impassible_bit) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
		// national borders
		{
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0003f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_national_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit | province::border::impassible_bit)) == province::border::national_bit) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
	} else {
		if(zoom > map::zoom_very_close) { // Render province borders
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0001f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_prov_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit | province::border::state_bit)) == 0) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
		if(zoom > map::zoom_close) { // Render state borders
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0002f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_state_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit | province::border::state_bit)) == province::border::state_bit) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
		// national borders
		{
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0003f); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_state_border]);
			for(auto b : borders) {
				if((state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit)) == province::border::national_bit) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
	}
	if(state.map_state.selected_province || (state.local_player_nation && state.current_scene.borders == game_scene::borders_granularity::nation)) {
		float const transition_min = map::zoom_close * 0.85f;
		float const transition_max = map::zoom_close * 1.15f;
		float blend = std::clamp((zoom - transition_min) / (transition_max - transition_min), 0.f, 1.f);
		blend = blend * blend * (3.f - 2.f * blend);
		glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.00085f + (0.0004f - 0.00085f) * blend); // width
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, textures[texture_state_border]);
		if(state.local_player_nation && state.current_scene.borders == game_scene::borders_granularity::nation) {
			for(auto b : borders) {
				auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
				auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
				if((state.world.province_get_nation_from_province_ownership(p0) == state.local_player_nation
					|| state.world.province_get_nation_from_province_ownership(p1) == state.local_player_nation)
				&& (state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit)) != 0) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		} else if(state.current_scene.borders == game_scene::borders_granularity::state) {
			auto owner = state.world.province_get_nation_from_province_ownership(state.map_state.selected_province);
			if(owner) {
				auto siid = state.world.province_get_state_membership(state.map_state.selected_province);
				//per state
				for(auto b : borders) {
					auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
					auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
					if((state.world.province_get_state_membership(p0) == siid
						|| state.world.province_get_state_membership(p1) == siid)
					&& (state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::state_bit | province::border::national_bit)) != 0) {
						glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
					}
				}
			}
		} else if(state.current_scene.borders == game_scene::borders_granularity::province) {
			for(auto b : borders) {
				auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
				auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
				if(p0 == state.map_state.selected_province || p1 == state.map_state.selected_province) {
					glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
				}
			}
		}
	}
	dcon::province_id prov{};
	glm::vec2 map_pos;
	if(!state.ui_state.under_mouse && state.map_state.screen_to_map(glm::vec2(state.mouse_x_position, state.mouse_y_position), screen_size, state.map_state.current_view(state), map_pos)) {
		map_pos *= glm::vec2(float(state.map_state.map_data.size_x), float(state.map_state.map_data.size_y));
		auto idx = int32_t(state.map_state.map_data.size_y - map_pos.y) * int32_t(state.map_state.map_data.size_x) + int32_t(map_pos.x);
		if(0 <= idx && size_t(idx) < state.map_state.map_data.province_id_map.size() && state.map_state.map_data.province_id_map[idx] < province::to_map_id(state.province_definitions.first_sea_province)) {
			auto fat_id = dcon::fatten(state.world, province::from_map_id(state.map_state.map_data.province_id_map[idx]));
			prov = province::from_map_id(state.map_state.map_data.province_id_map[idx]);
			float const transition_min = map::zoom_close * 0.85f;
			float const transition_max = map::zoom_close * 1.15f;
			float blend = std::clamp((zoom - transition_min) / (transition_max - transition_min), 0.f, 1.f);
			blend = blend * blend * (3.f - 2.f * blend);
			glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.00085f + (0.0004f - 0.00085f) * blend); // width
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, textures[texture_hover_border]);
			auto owner = state.world.province_get_nation_from_province_ownership(prov);
			if(owner && state.current_scene.borders == game_scene::borders_granularity::nation) {
				//per nation
				for(auto b : borders) {
					auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
					auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
					if((state.world.province_get_nation_from_province_ownership(p0) == owner
						|| state.world.province_get_nation_from_province_ownership(p1) == owner)
					&& (state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::national_bit)) != 0) {
						glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
					}
				}
			} else if(owner && state.current_scene.borders == game_scene::borders_granularity::state) {
				auto siid = state.world.province_get_state_membership(prov);
				//per state
				for(auto b : borders) {
					auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
					auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
					if((state.world.province_get_state_membership(p0) == siid
						|| state.world.province_get_state_membership(p1) == siid)
					&& (state.world.province_adjacency_get_type(b.adj) & (province::border::non_adjacent_bit | province::border::coastal_bit | province::border::state_bit | province::border::national_bit)) != 0) {
						glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
					}
				}
			} else if(owner && state.current_scene.borders == game_scene::borders_granularity::province)  {
				//per province
				for(auto b : borders) {
					auto p0 = state.world.province_adjacency_get_connected_provinces(b.adj, 0);
					auto p1 = state.world.province_adjacency_get_connected_provinces(b.adj, 1);
					if(p0 == prov || p1 == prov) {
						glDrawArrays(GL_TRIANGLE_STRIP, b.start_index, b.count);
					}
				}
			}
		}
	}
	// coasts
	{
		glUniform1f(shader_uniforms[shader_borders][uniform_width], 0.0004f); // width
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, textures[texture_coastal_border]);
		glBindVertexArray(vao_array[vo_coastal]);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_coastal]);
		glMultiDrawArrays(GL_TRIANGLE_STRIP, coastal_starts.data(), coastal_counts.data(), GLsizei(coastal_starts.size()));
	}

	if(zoom > map::zoom_close) { //only render if close enough
		if(!unit_arrow_vertices.empty() || !attack_unit_arrow_vertices.empty() || !retreat_unit_arrow_vertices.empty()
		|| !strategy_unit_arrow_vertices.empty() || !objective_unit_arrow_vertices.empty() || !other_objective_unit_arrow_vertices.empty()) {
			load_shader(shader_line_unit_arrow);
			glUniform1f(shader_uniforms[shader_line_unit_arrow][uniform_border_width], 0.005f); //width
			glUniform1i(shader_uniforms[shader_line_unit_arrow][uniform_unit_arrow], 0);
		}
		if(!unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_unit_arrow]);
			glBindVertexArray(vao_array[vo_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, unit_arrow_starts.data(), unit_arrow_counts.data(), (GLsizei)unit_arrow_counts.size());
		}
		if(!attack_unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_attack_unit_arrow]);
			glBindVertexArray(vao_array[vo_attack_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_attack_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, attack_unit_arrow_starts.data(), attack_unit_arrow_counts.data(), (GLsizei)attack_unit_arrow_counts.size());
		}
		if(!retreat_unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_retreat_unit_arrow]);
			glBindVertexArray(vao_array[vo_retreat_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_retreat_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, retreat_unit_arrow_starts.data(), retreat_unit_arrow_counts.data(), (GLsizei)retreat_unit_arrow_counts.size());
		}
		if(!strategy_unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_strategy_unit_arrow]);
			glBindVertexArray(vao_array[vo_strategy_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_strategy_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, strategy_unit_arrow_starts.data(), strategy_unit_arrow_counts.data(), (GLsizei)strategy_unit_arrow_counts.size());
		}
		if(!objective_unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_objective_unit_arrow]);
			glBindVertexArray(vao_array[vo_objective_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_objective_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, objective_unit_arrow_starts.data(), objective_unit_arrow_counts.data(), (GLsizei)objective_unit_arrow_counts.size());
		}
		if(!other_objective_unit_arrow_vertices.empty()) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textures[texture_other_objective_unit_arrow]);
			glBindVertexArray(vao_array[vo_other_objective_unit_arrow]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_other_objective_unit_arrow]);
			glMultiDrawArrays(GL_TRIANGLE_STRIP, other_objective_unit_arrow_starts.data(), other_objective_unit_arrow_counts.data(), (GLsizei)other_objective_unit_arrow_counts.size());
		}
	}

	if(!drag_box_vertices.empty()) {
		glUseProgram(shaders[shader_drag_box]);
		glUniform1f(shader_uniforms[shader_drag_box][uniform_gamma], state.user_settings.gamma);
		glBindVertexArray(vao_array[vo_drag_box]);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_drag_box]);
		glDrawArrays(GL_TRIANGLES, 0, (GLsizei)drag_box_vertices.size());
	}

	// Country names go with the political view: they fade through the second half
	// of its cross-fade to the close-up terrain (see political_zoom_blend) and are
	// gone once that finishes.
	float const label_blend = std::clamp((zoom / map::zoom_close - 0.85f) / 0.3f, 0.f, 1.f);
	float const label_fade = 1.f - std::clamp(label_blend * 2.f - 1.f, 0.f, 1.f);
	if(state.user_settings.map_label != sys::map_label_mode::none && label_fade > 0.f) {
		auto const& f = state.font_collection.get_font(state, text::font_selection::map_font);
		load_shader(shader_text_line);
		glUniform1i(shader_uniforms[shader_text_line][uniform_texture_sampler], 0);
		glUniform1f(glGetUniformLocation(shaders[shader_text_line], "label_fade"), label_fade);
		glUniform1f(shader_uniforms[shader_text_line][uniform_is_black], state.user_settings.black_map_font ? 1.f : 0.f);
		if((!state.cheat_data.province_names || zoom < map::zoom_very_close) && !text_line_vertices.empty()) {
			glUniform1f(shader_uniforms[shader_text_line][uniform_opaque], 0.f);
			glBindVertexArray(vao_array[vo_text_line]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_text_line]);
			for(uint32_t i = 0; i < uint32_t(text_line_texture_per_quad.size()); i++) {
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, text_line_texture_per_quad[i]);
				glDrawArrays(GL_TRIANGLES, i * 6, 6);
			}
		}
	}

		/*
		else if(state.cheat_data.province_names) {
			glUniform1f(15, 1.f);
			glBindVertexArray(vao_array[vo_province_text_line]);
			glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_province_text_line]);
			glDrawArrays(GL_TRIANGLES, 0, (GLsizei)province_text_line_vertices.size());
		}
	}*/

#if 1
	if(zoom > map::zoom_close && state.user_settings.render_models) {
		constexpr float dist_step = 1.77777f;
		// Render standing objects
		glEnable(GL_DEPTH_TEST);
		glClear(GL_DEPTH_BUFFER_BIT);
		glClearDepth(-1.f);
		glDepthFunc(GL_GREATER);
		load_shader(shader_map_standing_object);
		glBindVertexArray(vao_array[vo_static_mesh]);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_static_mesh]);
		// Opt-in actor inspection: hide static world presentation (stations,
		// factories, forts and naval bases) but retain the exact infantry draw
		// path.  This makes a close visual diagnosis of the skeletal actor
		// possible without confusing it with unrelated static-model defects.
		bool const avatar_only_diagnostic = std::getenv("ALICE_AVATAR_ONLY") != nullptr;
		
		//for(uint32_t i = 0; i < uint32_t(static_mesh_starts.size()); i++) {
		//	glActiveTexture(GL_TEXTURE0);
		//	glBindTexture(GL_TEXTURE_2D, static_mesh_textures[i]);
		//	glUniform2f(12, 0.f, float(i * 8));
		//	glUniform1f(13, 0.f);
		//	glUniform1f(14, -0.75f);
		//	glDrawArrays(GL_TRIANGLES, static_mesh_starts[i], static_mesh_counts[i]);
		//}

		auto draw_actor_ranges = [&](display_data::skinned_infantry_actor_resource const& drawn, GLuint flag_texture = 0, bool emblem_only = false) {
			glActiveTexture(GL_TEXTURE0);
			glFrontFace(GL_CW); // left-handed source data, see xac_point_to_map_space
			bool depth_write = true;
			for(auto const& range : drawn.ranges) { // opaque ranges come first
				if(emblem_only && !range.is_emblem) continue;
				if(range.translucent && depth_write) {
					glDepthMask(GL_FALSE);
					depth_write = false;
				}
				glBindTexture(GL_TEXTURE_2D, range.is_flag ? flag_texture : (range.texture ? range.texture : drawn.texture));
				// Mode 3 skins normally and adds fold shading to the flag cloth.
				if(range.is_flag && drawn.fold_texture) {
					glActiveTexture(GL_TEXTURE1);
					glBindTexture(GL_TEXTURE_2D, drawn.fold_texture);
					glActiveTexture(GL_TEXTURE0);
					glUniform1i(shader_uniforms[shader_map_skinned_infantry][uniform_skinning_debug_mode], 3);
				}
				glDrawArrays(GL_TRIANGLES, range.first, range.count);
				if(range.is_flag) glUniform1i(shader_uniforms[shader_map_skinned_infantry][uniform_skinning_debug_mode], 0);
			}
			if(!depth_write) glDepthMask(GL_TRUE);
			glFrontFace(GL_CCW);
		};
		enum class world_clip { idle, move, attack };
		std::vector<emfx::xac_mat4x4> world_palette;
		auto bind_world_actor = [&](std::string const& name, world_clip clip) -> display_data::skinned_infantry_actor_resource const* {
			auto const found = state.map_state.map_data.skinned_infantry_resource_by_actor.find(name);
			if(found == state.map_state.map_data.skinned_infantry_resource_by_actor.end()) return nullptr;
			auto& resource = state.map_state.map_data.skinned_infantry_actor_resources[found->second];
			if(resource.vao == 0 || resource.vertex_count <= 0) return nullptr;
			auto const* motion = &resource.idle_motion;
			if(clip == world_clip::move && !resource.moving_motion.submotions.empty()) motion = &resource.moving_motion;
			if(clip == world_clip::attack && !resource.attack_motion.submotions.empty()) motion = &resource.attack_motion;
			resource.pose.clear();
			if(!motion->submotions.empty()) emfx::sample_xsm_pose(*motion, time_counter, resource.pose);
			emfx::compose_xsm_skinning_palette(resource.actor, resource.pose, resource.palette);
			if(resource.palette.empty() || resource.palette.size() > display_data::max_skinned_infantry_bones) return nullptr;
			for(auto const& matrix : resource.palette)
				for(float component : matrix.m)
					if(!std::isfinite(component)) return nullptr;
			emfx::xac_skinning_to_map_space(resource.palette, resource.scale, world_palette);
			load_shader(shader_map_skinned_infantry);
			glUniform1i(shader_uniforms[shader_map_skinned_infantry][uniform_skinning_debug_mode], 0);
			glUniformMatrix4fv(shader_uniforms[shader_map_skinned_infantry][uniform_bone_palette],
				GLsizei(world_palette.size()), GL_FALSE, world_palette.front().m);
			glBindVertexArray(resource.vao);
			return &resource;
		};
		auto place_world_actor = [&](display_data::skinned_infantry_actor_resource const& drawn, glm::vec2 pos, float facing, float topview, GLuint flag_texture = 0) {
			glUniform2f(shader_uniforms[shader_map_skinned_infantry][uniform_model_offset], pos.x, pos.y);
			glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_facing], facing);
			glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_topview_fixup], topview);
			draw_actor_ranges(drawn, flag_texture);
		};
		struct unit_flag {
			glm::vec2 pos;
			dcon::nation_id owner;
		};
		std::vector<unit_flag> land_flags;
		std::vector<unit_flag> naval_flags;
		auto draw_unit_flags = [&](char const* actor_name, std::vector<unit_flag> const& flags) {
			if(flags.empty()) return;
			// Resolve first: loading a flag on first use changes GL texture state.
			std::vector<GLuint> textures;
			for(auto const& flag : flags) {
				auto const identity = flag.owner ? state.world.nation_get_identity_from_identity_holder(flag.owner)
					: state.national_definitions.rebel_id;
				textures.push_back(identity ? ogl::get_flag_handle(state, identity,
					flag.owner ? culture::get_current_flag_type(state, flag.owner) : culture::flag_type::default_flag) : 0);
			}
			auto const* actor = bind_world_actor(actor_name, world_clip::idle);
			if(!actor) return;
			// Unrotated, the cloth's front and the pole's closed side face the viewer.
			for(size_t i = 0; i < flags.size(); ++i)
				if(textures[i]) place_world_actor(*actor, flags[i].pos, 0.5f * glm::pi<float>(), -0.75f, textures[i]);
		};
		if(!avatar_only_diagnostic) {
		if(!state.map_state.map_data.building_placements_loaded) load_building_placements(state);
		static display_data::building_placement const no_placement;
		auto placement_of = [&](dcon::province_id p) -> display_data::building_placement const& {
			auto const& all = state.map_state.map_data.building_placements;
			return size_t(p.index()) < all.size() ? all[size_t(p.index())] : no_placement;
		};
		// An authored rotation turns the model's +X axis to bearing -rotation.
		auto authored_facing = [](float rotation) { return rotation + 0.5f * glm::pi<float>(); };
		auto port_position = [&](dcon::province_id p) { return placement_of(p).naval_base.value_or(duplicates::get_port_location(state, p)); };
		auto port_facing = [&](dcon::province_id p, glm::vec2 at) {
			if(auto const& authored = placement_of(p).naval_base_rotation) return authored_facing(*authored);
			auto const land = state.world.province_get_mid_point(p); // +X is the landward side
			return authored_facing(-glm::atan(land.y - at.y, land.x - at.x));
		};
		// Capitals: the original `capital` billboard (interface/mapitems.gfx), on
		// the ground beneath every model so counters and units stay readable.
		if(auto const* marker = bind_world_actor("capital_billboard", world_clip::idle)) {
			glDisable(GL_DEPTH_TEST);
			glDisable(GL_CULL_FACE);
			state.world.for_each_nation([&](dcon::nation_id n) {
				auto const capital = state.world.nation_get_capital(n);
				if(!capital || state.world.province_get_nation_from_province_ownership(capital) != n) return;
				auto const& authored = placement_of(capital);
				auto const pos = authored.city ? *authored.city : state.world.province_get_mid_point(capital);
				place_world_actor(*marker, pos, 0.5f * glm::pi<float>(), 0.f);
			});
			glEnable(GL_CULL_FACE);
			glEnable(GL_DEPTH_TEST);
		}
		// The compass turning under selected units: `selection_projection` (interface/mapitems.gfx).
		if(!state.selected_armies.empty() || !state.selected_navies.empty()) {
			if(auto const* compass = bind_world_actor("selection_projection", world_clip::idle)) {
				std::vector<dcon::province_id> places;
				auto add_place = [&](dcon::province_id p) {
					if(p && std::find(places.begin(), places.end(), p) == places.end())
						places.push_back(p);
				};
				for(auto a : state.selected_armies)
					if(state.world.army_is_valid(a)) add_place(state.world.army_get_location_from_army_location(a));
				auto const land_places = places.size();
				for(auto n : state.selected_navies)
					if(state.world.navy_is_valid(n)) add_place(state.world.navy_get_location_from_navy_location(n));
				glDisable(GL_DEPTH_TEST);
				glDisable(GL_CULL_FACE);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE); // additative = yes
				for(size_t i = 0; i < places.size(); ++i) {
					auto const pos = i < land_places ? duplicates::get_army_location(state, places[i]) : duplicates::get_navy_location(state, places[i]);
					place_world_actor(*compass, pos, 0.5f * glm::pi<float>() + std::fmod(time_counter * 0.1f * 2.f * glm::pi<float>(), 2.f * glm::pi<float>()), -0.75f); // seen at the same angle as the models
				}
				glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
				glEnable(GL_CULL_FACE);
				glEnable(GL_DEPTH_TEST);
			}
		}
		// Buildings. Every model is the actor authored in interface/buildings.gfx or
		// cities.gfx, so scale, skeleton and each material's texture are original.
		// Train stations
		if(auto const* actor = bind_world_actor("building_trainstation", world_clip::idle)) {
			for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
				auto const level = state.world.province_get_building_level(p, uint8_t(economy::province_building_type::railroad));
				if(level > 0) {
					auto pos = placement_of(p).railroad.value_or(state.world.province_get_mid_point(p) + glm::vec2(-dist_step, dist_step));
					place_world_actor(*actor, pos, authored_facing(placement_of(p).railroad_rotation.value_or(0.f)), -0.75f);
				}
			}
		}
		// Naval bases, with or without docked ships
		for(uint32_t tier = 1; tier <= 6; ++tier) {
			for(bool const with_ships : { false, true }) {
				auto const* actor = bind_world_actor("building_naval_base" + std::to_string(tier) + (with_ships ? "_ships" : ""), world_clip::idle);
				if(!actor) continue;
				for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
					dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
					if(state.world.province_get_building_level(p, uint8_t(economy::province_building_type::naval_base)) != tier) continue;
					if(!state.world.province_get_port_to(p)) continue;
					auto units = state.world.province_get_navy_location_as_location(p);
					if((units.begin() != units.end()) != with_ships) continue;
					auto p1 = port_position(p);
					place_world_actor(*actor, p1, port_facing(p, p1), -0.75f);
				}
			}
		}
		// Forts
		for(uint32_t tier = 1; tier <= 6; ++tier) {
			auto const* actor = bind_world_actor(tier == 1 ? std::string("building_fort") : "building_fort" + std::to_string(tier), world_clip::idle);
			if(!actor) continue;
			for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
				if(state.world.province_get_building_level(p, uint8_t(economy::province_building_type::fort)) != tier) continue;
				auto pos = placement_of(p).fort.value_or(state.world.province_get_mid_point(p) + glm::vec2(dist_step, -dist_step));
				place_world_actor(*actor, pos, authored_facing(placement_of(p).fort_rotation.value_or(0.f)), -0.75f);
			}
		}
		auto render_canal = [&](char const* name, uint32_t canal_id, float theta) {
			if(canal_id >= uint32_t(state.province_definitions.canals.size())
			|| canal_id >= uint32_t(state.province_definitions.canal_provinces.size()))
				return;
			auto const adj = state.province_definitions.canals[canal_id];
			if((state.world.province_adjacency_get_type(adj) & province::border::impassible_bit) != 0)
				return;
			if(auto const* actor = bind_world_actor(name, world_clip::idle))
				place_world_actor(*actor, state.world.province_get_mid_point(state.province_definitions.canal_provinces[canal_id]), theta, 0.f);
		};
		render_canal("Kiel_Canal", 0, 0.f);
		render_canal("Suez_Canal", 1, glm::pi<float>() / 2.f);
		render_canal("Panama_Canal", 2, 0.f);
		// Factory
		if(auto const* actor = bind_world_actor("building_factory", world_clip::idle)) {
			for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
				auto factories = state.world.province_get_factory_location_as_province(p);
				if(factories.begin() != factories.end()) {
					auto pos = placement_of(p).factory.value_or(state.world.province_get_mid_point(p) + glm::vec2(-dist_step, -dist_step));
					place_world_actor(*actor, pos, authored_facing(0.f), -0.75f);
				}
			}
		}
		// Blockaded
		if(auto const* actor = bind_world_actor("port_blockade", world_clip::idle)) {
			for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
				if(state.world.province_get_port_to(p) && military::province_is_blockaded(state, p)) {
					auto p1 = port_position(p);
					place_world_actor(*actor, p1, port_facing(p, p1), -0.75f);
				}
			}
		}
		}
		// Render armies
		auto render_regiment = [&](uint32_t index, military::unit_type type, float space) {
			std::string const sprite = type == military::unit_type::cavalry ? "Cavalry"
				: (type == military::unit_type::support ? "Artillery" : "Infantry");
			auto resolve_infantry_actor = [&](dcon::nation_id owner) -> display_data::avatar_actor_definition const* {
				auto const identity = state.world.nation_get_identity_from_identity_holder(owner);
				std::string actor_name;
				if(identity) {
					std::string const* culture = nullptr;
					if(size_t(identity.index()) < state.national_identity_graphical_cultures.size()
						&& !state.national_identity_graphical_cultures[identity.index()].empty()) {
						culture = &state.national_identity_graphical_cultures[identity.index()];
					} else {
						// `tests_scenario.bin` and existing saves predate this runtime-only
						// vector. Recover the original definition from the *active* V2/mod
						// filesystem, rather than silently selecting GenericInfantry.
						auto& recovered = state.map_state.map_data.recovered_graphical_cultures;
						auto recovered_it = recovered.find(uint32_t(identity.index()));
						if(recovered_it == recovered.end()) {
							std::string recovered_culture;
							auto const tag = nations::int_to_tag(state.world.national_identity_get_identifying_int(identity));
							auto const root = simple_fs::get_root(state.common_fs);
							auto const common = simple_fs::open_directory(root, NATIVE("common"));
							if(auto registry_file = simple_fs::open_file(common, NATIVE("countries.txt")); registry_file) {
								auto const registry_view = simple_fs::view_contents(*registry_file);
								std::string registry(registry_view.data, registry_view.data + registry_view.file_size);
								auto tag_pos = registry.find("\n" + tag);
								if(tag_pos == std::string::npos && registry.rfind(tag, 0) == 0) tag_pos = 0;
								if(tag_pos != std::string::npos) {
									auto const equal_pos = registry.find('=', tag_pos);
									auto const quote_begin = equal_pos == std::string::npos ? std::string::npos : registry.find('"', equal_pos);
									auto const quote_end = quote_begin == std::string::npos ? std::string::npos : registry.find('"', quote_begin + 1);
									if(quote_end != std::string::npos) {
										auto const country_path = registry.substr(quote_begin + 1, quote_end - quote_begin - 1);
										if(auto country_file = simple_fs::open_file(common, simple_fs::utf8_to_native(country_path)); country_file) {
											auto const country_view = simple_fs::view_contents(*country_file);
											std::string country(country_view.data, country_view.data + country_view.file_size);
											auto const key = country.find("graphical_culture");
											if(key != std::string::npos) {
												auto const equal = country.find('=', key);
												if(equal != std::string::npos) {
													auto begin = country.find_first_not_of(" \t\r\n", equal + 1);
													auto end = begin == std::string::npos ? begin : country.find_first_of(" \t\r\n#", begin);
													if(begin != std::string::npos) recovered_culture = country.substr(begin, end - begin);
												}
											}
										}
									}
								}
							}
							recovered_it = recovered.emplace(uint32_t(identity.index()), std::move(recovered_culture)).first;
						}
						if(!recovered_it->second.empty()) culture = &recovered_it->second;
					}
					if(culture) actor_name = *culture;
				}
				// Same order as the original executable: the unit's own sprite for the
				// culture, then that culture's infantry, then the generic infantry.
				std::string const culture_name = actor_name;
				auto const& by_name = state.map_state.map_data.avatar_actor_by_name;
				// Artillery is shown as the culture's infantry under the emblem of an
				// artillery actor: those actors' own soldiers are mostly interwar ones.
				auto found = by_name.find(culture_name + (sprite == "Artillery" ? std::string("Infantry") : sprite));
				if(found == by_name.end()) found = by_name.find(culture_name + "Infantry");
				if(found == by_name.end()) found = by_name.find("GenericInfantry");
				if(found == state.map_state.map_data.avatar_actor_by_name.end()) return nullptr;
				return &state.map_state.map_data.avatar_actor_definitions[found->second];
			};
			// The artillery actor that lends its emblem: the one of the culture that
			// owns the infantry actor, else the plain 19th century one.
			auto resolve_emblem = [&](display_data::avatar_actor_definition const& soldier) -> display_data::skinned_infantry_actor_resource* {
				auto culture_name = soldier.name;
				if(auto const suffix = culture_name.rfind("Infantry"); suffix != std::string::npos) culture_name.erase(suffix);
				for(auto const& name : { culture_name + "Artillery", culture_name + "Artillery3", std::string("PrussianGCArtillery"), std::string("FrenchGCArtillery3") }) {
					auto const found = state.map_state.map_data.skinned_infantry_resource_by_actor.find(name);
					if(found == state.map_state.map_data.skinned_infantry_resource_by_actor.end()) continue;
					auto& resource = state.map_state.map_data.skinned_infantry_actor_resources[found->second];
					for(auto const& range : resource.ranges)
						if(range.is_emblem) return &resource;
				}
				return nullptr;
			};
			auto const skinning_mode = std::getenv("ALICE_SKINNING_MODE");
			// Mesh 17 is the legacy static infantry shadow. It is not a shadow-only
			// silhouette; alongside a GPU-skinned actor it becomes a second malformed
			// infantry model. The skinned actor owns its complete presentation.
			if(index == 17
				&& !(skinning_mode && std::strcmp(skinning_mode, "static") == 0))
				return;
			bool const raw_skinning = skinning_mode && std::strcmp(skinning_mode, "raw") == 0;
			bool const weights_skinning = skinning_mode && std::strcmp(skinning_mode, "weights") == 0;
			bool const identity_skinning = skinning_mode && std::strcmp(skinning_mode, "identity") == 0;
			bool const bind_skinning = skinning_mode && std::strcmp(skinning_mode, "bind") == 0;
			bool const one_bone_skinning = skinning_mode && std::strcmp(skinning_mode, "onebone") == 0;
			// These retain the full skinned render path and sampled XSM pose, but
			// isolate the two animated channels before composition. They are a
			// diagnostic only: `animpos` animates translations, `animrot` animates
			// rotations. The untouched channel stays at the matching XAC bind value.
			bool const position_only_skinning = skinning_mode && std::strcmp(skinning_mode, "animpos") == 0;
			bool const rotation_only_skinning = skinning_mode && std::strcmp(skinning_mode, "animrot") == 0;
			bool const relative_rotation_skinning = skinning_mode && std::strcmp(skinning_mode, "animdelta") == 0;
			// XSM tracks are absolute local transforms in the XAC convention and are
			// used directly by the normal animated path.  The delta retargeting was
			// only needed to mask the quaternion-order error in the pose composer;
			// it stays reachable as the named `animdeltafull` diagnostic.
			bool const relative_transform_skinning = skinning_mode && std::strcmp(skinning_mode, "animdeltafull") == 0;
			// Same clip-bind delta, but composed on the opposite side of the
			// actor-local rotation. This isolates the remaining arm-pivot issue.
			bool const relative_transform_post_skinning = skinning_mode && std::strcmp(skinning_mode, "animdeltapost") == 0;
			bool const force_static_skinning = skinning_mode && std::strcmp(skinning_mode, "static") == 0;
			bool const is_model_pass = index == 11 || index == 15 || index == 18;
			bool draw_skinned_infantry = is_model_pass && !force_static_skinning;
			auto const* bound_infantry_motion = static_cast<emfx::xsm_context const*>(nullptr);
			display_data::skinned_infantry_actor_resource const* bound_resource = nullptr;
			bool static_mesh_bound = false;
			auto bind_static_mesh = [&]() {
				if(static_mesh_bound) return;
				load_shader(shader_map_standing_object);
				glBindVertexArray(vao_array[vo_static_mesh]);
				glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_static_mesh]);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, static_mesh_textures[index]);
				static_mesh_bound = true;
				bound_infantry_motion = nullptr;
			};
			// Palettes are sampled once per actor/clip in a pass even though an
			// attachment draw forces the parent's GL state to be bound again.
			std::unordered_map<display_data::skinned_infantry_actor_resource const*, emfx::xsm_context const*> sampled_motion;
			std::vector<emfx::xac_mat4x4> map_palette;
			// Places a rider (and the rider's own attachments) on its mount.
			glm::mat4 root_transform(1.f);
			bool has_root_transform = false;
			auto apply_root_transform = [&]() {
				if(!has_root_transform) return;
				for(auto& matrix : map_palette) {
					auto const placed = root_transform * glm::make_mat4(matrix.m);
					std::memcpy(matrix.m, glm::value_ptr(placed), sizeof(matrix.m));
				}
			};
			auto draw_actor_resource = [&](display_data::skinned_infantry_actor_resource const& drawn) { draw_actor_ranges(drawn); };
			auto bind_skinned_infantry = [&](display_data::skinned_infantry_actor_resource& resource, emfx::xsm_context const& motion) {
				if(bound_infantry_motion == &motion && bound_resource == &resource) return true;
				auto& last_sampled = sampled_motion[&resource];
				bool const needs_sampling = last_sampled != &motion;
				last_sampled = &motion;
				// XSM poses remain in actor-local space; composing supplies the
				// bind inverse needed by the GPU palette.
				auto assign_identity_palette = [&]() {
					resource.palette.assign(resource.actor.nodes.size(), {});
					for(auto& matrix : resource.palette)
						matrix.m[0] = matrix.m[5] = matrix.m[10] = matrix.m[15] = 1.f;
				};
				if(!needs_sampling) {
					// resource.palette already holds this clip's pose for this frame.
				} else if(raw_skinning || weights_skinning || identity_skinning || one_bone_skinning) {
					assign_identity_palette();
					if(one_bone_skinning && !resource.palette.empty()) {
						// A deliberately isolated palette test. Select the node through
						// ALICE_SKINNING_BONE (defaults to zero) and apply a small local
						// translation only to that palette entry. This exercises actual
						// bone IDs and weights without involving clip sampling.
						size_t controlled_bone = 0;
						if(auto const raw_bone = std::getenv("ALICE_SKINNING_BONE")) {
							char* end = nullptr;
							auto const parsed = std::strtoul(raw_bone, &end, 10);
							if(end != raw_bone && parsed < resource.palette.size())
								controlled_bone = size_t(parsed);
						}
						resource.palette[controlled_bone].m[12] = 5.f;
					}
				} else if(bind_skinning) {
					emfx::compose_xsm_skinning_palette(resource.actor, {}, resource.palette);
				} else {
					float animation_time = time_counter;
					// A fixed clip time makes two visual samples reproducible while
					// diagnosing shipped XSMs.  It is intentionally opt-in and leaves
					// normal real-time playback untouched.
					if(auto const raw_time = std::getenv("ALICE_ANIMATION_TIME")) {
						char* end = nullptr;
						auto const parsed = std::strtof(raw_time, &end);
						if(end != raw_time && std::isfinite(parsed)) animation_time = parsed;
					}
					emfx::sample_xsm_pose(motion, animation_time, resource.pose);
					if(position_only_skinning || rotation_only_skinning || relative_rotation_skinning || relative_transform_post_skinning) {
						auto normalize_quat = [](emfx::xac_vector4f q) {
							auto const length = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
							return length > 0.f ? emfx::xac_vector4f{ q.x / length, q.y / length, q.z / length, q.w / length }
								: emfx::xac_vector4f{ 1.f, 0.f, 0.f, 0.f };
						};
						auto multiply_quat = [&](emfx::xac_vector4f a, emfx::xac_vector4f b) {
							// XAC/XSM are serialized as (x,y,z,w), while the established
							// static conversion treats the first component as quaternion w.
							a = normalize_quat(a); b = normalize_quat(b);
							return normalize_quat({
								a.x*b.x - a.y*b.y - a.z*b.z - a.w*b.w,
								a.x*b.y + a.y*b.x + a.z*b.w - a.w*b.z,
								a.x*b.z - a.y*b.w + a.z*b.x + a.w*b.y,
								a.x*b.w + a.y*b.z - a.z*b.y + a.w*b.x });
						};
						for(auto& sampled : resource.pose) {
							for(auto const& node : resource.actor.nodes) {
								if(node.name != sampled.node_name) continue;
								if(position_only_skinning) sampled.rotation = node.rotation;
								if(rotation_only_skinning) sampled.position = node.position;
								if(relative_rotation_skinning || relative_transform_skinning || relative_transform_post_skinning) {
									if(relative_rotation_skinning) sampled.position = node.position;
									for(auto const& track : motion.submotions) {
										if(track.node_name != sampled.node_name) continue;
										if(relative_transform_skinning || relative_transform_post_skinning) {
											sampled.position = {
												node.position.x + sampled.position.x - track.bind_position.x,
												node.position.y + sampled.position.y - track.bind_position.y,
												node.position.z + sampled.position.z - track.bind_position.z };
										}
										auto const inverse_bind = emfx::xac_vector4f{ track.bind_rotation.x, -track.bind_rotation.y, -track.bind_rotation.z, -track.bind_rotation.w };
										auto const delta = multiply_quat(sampled.rotation, inverse_bind);
										sampled.rotation = relative_transform_post_skinning
											? multiply_quat(node.rotation, delta)
											: multiply_quat(delta, node.rotation);
										break;
									}
								}
								break;
							}
						}
					}
					if(relative_transform_skinning) {
						emfx::compose_xsm_retargeted_skinning_palette(resource.actor, motion, resource.pose, resource.palette);
					} else {
						emfx::compose_xsm_skinning_palette(resource.actor, resource.pose, resource.palette);
					}
				}
				if(resource.vertex_count <= 0 || resource.vao == 0 || resource.vbo == 0
					|| resource.palette.empty() || resource.palette.size() > display_data::max_skinned_infantry_bones) {
					return false;
				}
				for(auto const& matrix : resource.palette) {
					for(float component : matrix.m) {
						if(!std::isfinite(component)) return false;
					}
				}
				if(resource.texture == 0) {
					// A missing DDS must not produce a silently invisible country actor.
					// The established generic infantry texture is a visible fallback
					// while the actor/XAC diagnostic identifies the missing material.
					resource.texture = state.map_state.map_data.skinned_infantry_texture;
				}
				if(resource.texture == 0) {
					return false;
				}
				load_shader(shader_map_skinned_infantry);
				glUniform1i(shader_uniforms[shader_map_skinned_infantry][uniform_skinning_debug_mode], raw_skinning ? 1 : (weights_skinning ? 2 : 0));
				glBindVertexArray(resource.vao);
				glBindBuffer(GL_ARRAY_BUFFER, resource.vbo);
				emfx::xac_skinning_to_map_space(resource.palette, resource.scale, map_palette);
				apply_root_transform();
				glUniformMatrix4fv(shader_uniforms[shader_map_skinned_infantry][uniform_bone_palette],
					GLsizei(map_palette.size()), GL_FALSE, map_palette.front().m);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, resource.texture);
				bound_infantry_motion = &motion;
				bound_resource = &resource;
				static_mesh_bound = false;
				return true;
			};
			auto bind_attachment = [&](display_data::skinned_infantry_actor_resource& attachment,
				display_data::skinned_infantry_actor_resource const& parent, std::string const& node_name) {
				if(attachment.vertex_count <= 0 || attachment.vao == 0 || attachment.vbo == 0 || attachment.texture == 0
					|| parent.palette.empty()) return false;
				// Convert the parent node's sampled skin matrix back into its current
				// global transform once, then apply it rigidly to the attachment's
				// baked XAC vertices. Kept in emfx so real-asset regression tests
				// exercise exactly this renderer calculation.
				if(!emfx::compose_xsm_attachment_palette(parent.actor, parent.palette, node_name,
					attachment.actor.nodes.size(), attachment.palette)
					|| attachment.palette.size() > display_data::max_skinned_infantry_bones) return false;
				load_shader(shader_map_skinned_infantry);
				glUniform1i(shader_uniforms[shader_map_skinned_infantry][uniform_skinning_debug_mode], 0);
				// The parent node's position lives in the parent's scaled space.
				emfx::xac_skinning_to_map_space(attachment.palette, parent.scale, map_palette);
				// Attachments live inside the parent's hierarchy and inherit its actor
				// scale: rifles and helmets are authored to fit the unscaled body.
				for(auto& matrix : map_palette)
					for(int component : { 0, 1, 2, 4, 5, 6, 8, 9, 10 })
						matrix.m[component] *= parent.scale;
				apply_root_transform();
				glUniformMatrix4fv(shader_uniforms[shader_map_skinned_infantry][uniform_bone_palette],
					GLsizei(map_palette.size()), GL_FALSE, map_palette.front().m);
				// This replaced the parent's VAO, texture and palette, so the next
				// regiment sharing the same clip must bind its own state again.
				bound_infantry_motion = nullptr;
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, attachment.texture);
				glBindVertexArray(attachment.vao);
				glBindBuffer(GL_ARRAY_BUFFER, attachment.vbo);
				return true;
			};
			for(uint32_t i = 0; i < uint32_t(state.province_definitions.first_sea_province.index()); i++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
				auto units = state.world.province_get_army_location_as_location(p);
				if(state.map_state.visible_provinces[province::to_map_id(p)]
				&& units.begin() != units.end()) {
					// One unit model stands in a province, except that a battle shows one
					// model per side and two or more separate armies show the two largest.
					// Each shows its most numerous unit type, ties going infantry,
					// cavalry, artillery; a rider and horse count as one model.
					struct shown_model {
						int32_t infantry = 0;
						int32_t cavalry = 0;
						int32_t support = 0;
						int32_t lead_size = 0;
						dcon::army_id lead;
						int32_t total() const { return infantry + cavalry + support; }
						military::unit_type shown_type() const {
							if(infantry >= cavalry && infantry >= support) return military::unit_type::infantry;
							return cavalry >= support ? military::unit_type::cavalry : military::unit_type::support;
						}
						void add(shown_model const& other) {
							infantry += other.infantry;
							cavalry += other.cavalry;
							support += other.support;
							if(other.lead_size > lead_size) {
								lead_size = other.lead_size;
								lead = other.lead;
							}
						}
					};
					shown_model models[2];
					dcon::land_battle_id battle;
					for(const auto unit : units) {
						if(!battle) battle = unit.get_army().get_battle_from_army_battle_participation();
					}
					for(const auto unit : units) {
						auto const army = unit.get_army();
						shown_model candidate;
						for(const auto sm : army.get_army_membership()) {
							switch(state.military_definitions.unit_base_definitions[sm.get_regiment().get_type()].type) {
							case military::unit_type::infantry: ++candidate.infantry; break;
							case military::unit_type::cavalry: ++candidate.cavalry; break;
							case military::unit_type::support: ++candidate.support; break;
							default: break;
							}
						}
						candidate.lead_size = candidate.total();
						candidate.lead = army.id;
						if(candidate.lead_size == 0) continue;
						if(battle) {
							if(army.get_battle_from_army_battle_participation().id != battle) continue;
							// Outside a war the battle is a nation against rebels.
							auto const war = state.world.land_battle_get_war_from_land_battle_in_war(battle);
							auto const controller = army.get_controller_from_army_control().id;
							bool const second_side = war ? !military::is_attacker(state, war, controller) : bool(controller);
							models[second_side ? 1 : 0].add(candidate);
						} else if(candidate.lead_size > models[0].lead_size) {
							models[1] = models[0];
							models[0] = candidate;
						} else if(candidate.lead_size > models[1].lead_size) {
							models[1] = candidate;
						}
					}
					bool const two_models = models[0].total() > 0 && models[1].total() > 0;
					bool const any_cavalry = models[0].shown_type() == military::unit_type::cavalry
						|| models[1].shown_type() == military::unit_type::cavalry;
					for(int32_t slot = 0; slot < 2; ++slot) {
						auto const& shown = models[slot];
						if(shown.total() == 0 || shown.shown_type() != type) continue;
						auto p1 = state.world.province_get_mid_point(p);
						// Horses are about eleven map units long, soldiers about four wide.
						if(two_models) p1.x += (slot == 0 ? -1.f : 1.f) * (any_cavalry ? 6.f : 4.f);
						auto p2 = p1;
						dcon::nation_id const infantry_owner = state.world.army_get_controller_from_army_control(shown.lead);
						bool const infantry_is_fighting = bool(battle);
						bool infantry_is_moving = false;
						p2.y -= 1.f; // the original's resting units face the viewer
						if(infantry_is_fighting) {
							p2 = p1;
							if(two_models) p2.x += slot == 0 ? 1.f : -1.f; // face the enemy
						} else if(auto path = state.world.army_get_path(shown.lead); path.size() > 0) {
							infantry_is_moving = true;
							p2 = state.world.province_get_mid_point(path[path.size() - 1]);
						}
						if(is_model_pass) {
							if(auto const* actor = resolve_infantry_actor(infantry_owner)) {
								// This diagnostic is emitted only when selection changes. It proves
								// the running map path resolved the installed definition rather
								// than the legacy hard-coded generic actor.
								if(actor->name != state.map_state.map_data.last_resolved_infantry_actor) {
									state.map_state.map_data.last_resolved_infantry_actor = actor->name;
									OutputDebugStringA(("[Alice avatars] owner culture actor=" + actor->name + " xac=" + actor->actor_file
										+ " idle=" + actor->idle_file + "\\n").c_str());
									// OutputDebugString is not normally visible to a player.  When the
									// opt-in diagnostic is enabled, record the *resolved* actor too;
									// cache creation alone cannot prove that a live regiment selected it.
									if(std::getenv("ALICE_AVATAR_DIAGNOSTICS")
										&& state.map_state.map_data.diagnostic_logged_infantry_actors.insert(actor->name).second) {
									auto const diagnostic_path = std::getenv("ALICE_AVATAR_DIAGNOSTIC_FILE");
									std::ofstream diagnostic(diagnostic_path && *diagnostic_path
										? diagnostic_path : "Alice-Avatar-Diagnostic.log", std::ios::app);
										diagnostic << "selected_actor=" << actor->name
											<< " xac=" << actor->actor_file
										<< " idle=" << actor->idle_file << '\n';
									}
								}
							}
						}
						// Mesh 17 is the established shadow pass.  It must never draw the
						// full actor: doing so renders a second infantryman before mesh 11
						// performs the real model pass.  Keep the original shadow XAC in
						// that pass and draw actor-only equipment in the model pass below.
						display_data::skinned_infantry_actor_resource* resource = nullptr;
						display_data::skinned_infantry_actor_resource* mount = nullptr;
						display_data::avatar_actor_definition const* selected_actor = nullptr;
						if(draw_skinned_infantry) {
							if(auto const* actor = resolve_infantry_actor(infantry_owner)) {
								selected_actor = actor;
								auto it = state.map_state.map_data.skinned_infantry_resource_by_actor.find(actor->name);
								if(it != state.map_state.map_data.skinned_infantry_resource_by_actor.end())
									resource = &state.map_state.map_data.skinned_infantry_actor_resources[it->second];
							}
							// units/cavalry.txt: sprite_mount = GenericMount at Saddle_Node. Only
							// a rider that really resolved to a Cavalry actor has riding clips.
							if(resource && selected_actor->name.ends_with("Cavalry")) {
								auto it = state.map_state.map_data.skinned_infantry_resource_by_actor.find("GenericMount");
								if(it != state.map_state.map_data.skinned_infantry_resource_by_actor.end())
									mount = &state.map_state.map_data.skinned_infantry_actor_resources[it->second];
							}
						}
						bool draw_this_infantry = resource != nullptr;
						if(is_model_pass) // the pole's offset from the unit is authored in the mesh; a little more keeps it clear of the model
							land_flags.push_back({ glm::vec2(p1.x - 1.2f, p1.y + space + dist_step), infantry_owner });
						has_root_transform = false;
						if(draw_this_infantry && mount) {
							auto const* mount_motion = &mount->idle_motion;
							if(infantry_is_fighting && !mount->attack_motion.submotions.empty()) mount_motion = &mount->attack_motion;
							else if(infantry_is_moving && !mount->moving_motion.submotions.empty()) mount_motion = &mount->moving_motion;
							bound_infantry_motion = nullptr;
							std::vector<emfx::xac_mat4x4> saddle;
							if(bind_skinned_infantry(*mount, *mount_motion)
								&& emfx::compose_xsm_attachment_palette(mount->actor, mount->palette, "Saddle_Node", 1, saddle)) {
								glUniform2f(shader_uniforms[shader_map_skinned_infantry][uniform_model_offset], p1.x, p1.y + space + dist_step);
								glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_facing], -glm::atan(p2.y - p1.y, p2.x - p1.x));
								glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_topview_fixup], -0.75f);
								draw_actor_resource(*mount);
								emfx::xac_skinning_to_map_space(saddle, mount->scale, map_palette);
								root_transform = glm::make_mat4(map_palette.front().m);
								for(int axis = 0; axis < 3; ++axis)
									root_transform[axis] *= mount->scale;
								has_root_transform = true;
							}
							bound_infantry_motion = nullptr;
						}
						if(draw_this_infantry) {
							auto const* motion = &resource->idle_motion;
							// Test-only state override for installed-asset visual checks. It
							// selects the actor's authentic XSM; ordinary gameplay continues
							// to use path/battle state when the variable is absent.
							auto const* requested_animation = std::getenv("ALICE_ANIMATION_STATE");
							if(requested_animation && std::strcmp(requested_animation, "attack") == 0
								&& !resource->attack_motion.submotions.empty()) motion = &resource->attack_motion;
							else if(requested_animation && std::strcmp(requested_animation, "move") == 0
								&& !resource->moving_motion.submotions.empty()) motion = &resource->moving_motion;
							else if(infantry_is_fighting && !resource->attack_motion.submotions.empty()) motion = &resource->attack_motion;
							else if(infantry_is_moving && !resource->moving_motion.submotions.empty()) motion = &resource->moving_motion;
							if(!bind_skinned_infantry(*resource, *motion)) draw_this_infantry = bind_skinned_infantry(*resource, resource->idle_motion);
						}
						if(!draw_this_infantry) bind_static_mesh();
						auto const active_shader = draw_this_infantry ? shader_map_skinned_infantry : shader_map_standing_object;
						glUniform2f(shader_uniforms[active_shader][uniform_model_offset], p1.x, p1.y + space + dist_step);
						auto theta = glm::atan(p2.y - p1.y, p2.x - p1.x);
						glUniform1f(shader_uniforms[active_shader][uniform_target_facing], -theta);
						glUniform1f(shader_uniforms[active_shader][uniform_target_topview_fixup], -0.75f);
						if(draw_this_infantry)
							draw_actor_resource(*resource);
						else
							glDrawArrays(GL_TRIANGLES, static_mesh_starts[index], static_mesh_counts[index]);
						if(draw_this_infantry && selected_actor) {
							for(auto const& attachment_definition : selected_actor->attachments) {
								// Mesh 17 is intentionally suppressed for animated infantry: its
								// legacy payload contains a second full soldier as well as the
								// old shadow.  Draw the original shadow actor here instead, at the
								// `Root` node explicitly authored by avatars.gfx.  This retains the
								// original resource and parent transform without restoring the
								// duplicate static-body regression.
								auto const attachment_index = state.map_state.map_data.skinned_infantry_resource_by_actor.find(attachment_definition.name);
								if(attachment_index == state.map_state.map_data.skinned_infantry_resource_by_actor.end()) continue;
								auto& attachment = state.map_state.map_data.skinned_infantry_actor_resources[attachment_index->second];
								if(!bind_attachment(attachment, *resource, attachment_definition.node)) continue;
								if(std::getenv("ALICE_AVATAR_DIAGNOSTICS")) {
									auto const diagnostic_key = selected_actor->name + "@" + attachment_definition.name + "@" + attachment_definition.node;
									if(state.map_state.map_data.diagnostic_logged_infantry_attachments.insert(diagnostic_key).second) {
										auto const diagnostic_path = std::getenv("ALICE_AVATAR_DIAGNOSTIC_FILE");
										std::ofstream diagnostic(diagnostic_path && *diagnostic_path
											? diagnostic_path : "Alice-Avatar-Diagnostic.log", std::ios::app);
										diagnostic << "attachment_draw actor=" << selected_actor->name
											<< " attachment=" << attachment_definition.name
											<< " node=" << attachment_definition.node
											<< " vertices=" << attachment.vertex_count
											<< " parent_bones=" << resource->actor.nodes.size() << '\n';
									}
								}
								glUniform2f(shader_uniforms[shader_map_skinned_infantry][uniform_model_offset], p1.x, p1.y + space + dist_step);
								glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_facing], -theta);
								glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_topview_fixup], -0.75f);
								draw_actor_resource(attachment);
							}
							if(type == military::unit_type::support) {
								if(auto* emblem = resolve_emblem(*selected_actor); emblem && bind_skinned_infantry(*emblem, emblem->idle_motion)) {
									glUniform2f(shader_uniforms[shader_map_skinned_infantry][uniform_model_offset], p1.x, p1.y + space + dist_step);
									glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_facing], -theta);
									glUniform1f(shader_uniforms[shader_map_skinned_infantry][uniform_target_topview_fixup], -0.75f);
									draw_actor_ranges(*emblem, 0, true);
									bound_infantry_motion = nullptr;
								}
							}
						}
					}
				}
			}
		};
		render_regiment(17, military::unit_type::infantry, dist_step); // legacy static shadow
		render_regiment(17, military::unit_type::cavalry, 0.f); //shadow
		render_regiment(17, military::unit_type::support, -dist_step); //shadow
		render_regiment(11, military::unit_type::infantry, -dist_step); //infantry
		render_regiment(15, military::unit_type::cavalry, -dist_step); //horse
		render_regiment(18, military::unit_type::support, -dist_step); //artillery
		// Render navies
		// One ship per sea province: the most numerous class of the largest fleet,
		// using the actor and clips authored in interface/ships.gfx.
		auto ship_actor_name = [&](military::unit_definition const& def) -> std::string {
			static const std::unordered_map<std::string_view, char const*> sprites = {
				{ "frigate", "GenericFrigate" }, { "manowar", "GenericManowar" }, { "clipper_transport", "GenericTransportship" },
				{ "steam_transport", "GenericSteam_Transport" }, { "commerce_raider", "GenericRaider" }, { "cruiser", "GenericCruiser" },
				{ "ironclad", "GenericIronclad" }, { "monitor", "GenericMonitor" }, { "battleship", "GenericBattleship" },
				{ "dreadnought", "GenericDreadnought" } };
			if(auto const it = sprites.find(state.to_string_view(def.name)); it != sprites.end()) return it->second;
			switch(def.type) {
			case military::unit_type::transport: return "GenericTransportship";
			case military::unit_type::light_ship: return "GenericFrigate";
			default: return "GenericManowar";
			}
		};
		for(uint32_t i = uint32_t(state.province_definitions.first_sea_province.index()); i < state.world.province_size(); i++) {
			dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(i));
			if(!state.map_state.visible_provinces[province::to_map_id(p)]) continue;
			dcon::navy_id shown;
			int32_t shown_size = 0;
			std::map<dcon::unit_type_id::value_base_t, int32_t> classes;
			for(const auto unit : state.world.province_get_navy_location_as_location(p)) {
				std::map<dcon::unit_type_id::value_base_t, int32_t> counts;
				int32_t size = 0;
				for(const auto member : unit.get_navy().get_navy_membership()) {
					++counts[static_cast<dcon::unit_type_id::value_base_t>(member.get_ship().get_type().index())];
					++size;
				}
				if(size > shown_size) {
					shown = unit.get_navy().id;
					shown_size = size;
					classes = std::move(counts);
				}
			}
			if(shown_size == 0) continue;
			auto best = classes.begin();
			for(auto it = classes.begin(); it != classes.end(); ++it)
				if(it->second > best->second) best = it;
			auto const& def = state.military_definitions.unit_base_definitions[dcon::unit_type_id(static_cast<dcon::unit_type_id::value_base_t>(best->first))];
			auto const p1 = duplicates::get_navy_location(state, p);
			auto p2 = p1 - glm::vec2(0.f, 1.f); // resting ships face the viewer
			auto clip = world_clip::idle;
			if(state.world.navy_get_battle_from_navy_battle_participation(shown)) {
				clip = world_clip::attack;
			} else if(auto path = state.world.navy_get_path(shown); path.size() > 0) {
				clip = world_clip::move;
				p2 = duplicates::get_navy_location(state, path[path.size() - 1]);
			}
			if(auto const* actor = bind_world_actor(ship_actor_name(def), clip))
				place_world_actor(*actor, p1, -glm::atan(p2.y - p1.y, p2.x - p1.x), -0.75f);
			naval_flags.push_back({ p1, state.world.navy_get_controller_from_navy_control(shown) });
		}
		draw_unit_flags("Flag", land_flags);
		draw_unit_flags("FlagFloating", naval_flags);

		for(uint32_t i = 0; i < 3 * 3; i++) {
			// Generic_house_3_* are the small buildings_01 meshes, _1_* the largest.
			auto const* actor = bind_world_actor("Generic_house_" + std::to_string(3 - i / 3) + "_" + std::to_string(i % 3 + 1), world_clip::idle);
			if(!actor) continue;
			for(uint32_t j = 0; j < uint32_t(state.province_definitions.first_sea_province.index()); j++) {
				dcon::province_id p = dcon::province_id(dcon::province_id::value_base_t(j));
				if(state.world.province_get_demographics(p, demographics::total) >= float(i * 100000.f)) {
					// 1 2 3 -- 1
					// 1 2 3 -- 2
					// 1 2 3 -- 3
					auto pos = state.world.province_get_mid_point(p);
					pos.x += float(i % 3) * 2.5f - 2.5f;
					pos.y += float(i / 3) * 2.5f - 2.5f;
					place_world_actor(*actor, pos, 2.f * glm::pi<float>() * (float(rng::reduce(p.index() + j + i, 1000)) / 1000.f), -0.75f);
				}
			}
		}
		glDisable(GL_DEPTH_TEST);
	}
#endif

	glBindVertexArray(0);
	glDisable(GL_CULL_FACE);

	if(ogl::msaa_enabled(state)) {
		glBindFramebuffer(GL_READ_FRAMEBUFFER, state.open_gl.msaa_framebuffer);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, state.open_gl.msaa_interbuffer);
		glBlitFramebuffer(0, 0, GLint(screen_size.x), GLint(screen_size.y), 0, 0, GLint(screen_size.x), GLint(screen_size.y), GL_COLOR_BUFFER_BIT, GL_NEAREST);
		// 3. now render quad with scene's visuals as its texture image
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		// draw Screen quad
		glUseProgram(state.open_gl.msaa_shader_program);
		glUniform1f(state.open_gl.msaa_uniform_gaussian_blur, state.user_settings.gaussianblur_level);
		glUniform2f(state.open_gl.msaa_uniform_screen_size, screen_size.x, screen_size.y);
		//
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, state.open_gl.msaa_texture); // use the now resolved color attachment as the quad's texture
		glBindVertexArray(state.open_gl.msaa_vao);
		//glBindBuffer(GL_ARRAY_BUFFER, state.open_gl.msaa_vbo);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	}
}

GLuint load_province_map(std::vector<uint16_t>& province_index, uint32_t size_x, uint32_t size_y) {
	GLuint texture_handle;
	glGenTextures(1, &texture_handle);
	if(texture_handle) {
		glBindTexture(GL_TEXTURE_2D, texture_handle);

		// Create a texture with only one byte color
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RG8, size_x, size_y);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size_x, size_y, GL_RG, GL_UNSIGNED_BYTE, &province_index[0]);
		glBindTexture(GL_TEXTURE_2D, 0);
		ogl::set_gltex_parameters(texture_handle, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
	}
	return texture_handle;
}

void display_data::gen_prov_color_texture(GLuint texture_handle, std::vector<uint32_t> const& prov_color, uint8_t layers) {
	if(layers == 1) {
		glBindTexture(GL_TEXTURE_2D, texture_handle);
	} else {
		glBindTexture(GL_TEXTURE_2D_ARRAY, texture_handle);
	}
	uint32_t rows = ((uint32_t)prov_color.size()) / 256;
	uint32_t left_on_last_row = ((uint32_t)prov_color.size()) % 256;

	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t width = 256;
	uint32_t height = rows;

	if(layers == 1) {
		glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &prov_color[0]);
	} else {
		// Set the texture data for each layer
		for(int i = 0; i < layers; i++) {
			glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, x, y, i, width, height / layers, 1, GL_RGBA, GL_UNSIGNED_BYTE, &prov_color[i * (prov_color.size() / layers)]);
		}
	}

	x = 0;
	y = rows;
	width = left_on_last_row;
	height = 1;

	// SCHOMBERT: added a conditional to block reading from after the end in the case it is evenly divisible by 256
	// SCHOMBERT: that looks right to me, but I don't fully understand the intent
	if(left_on_last_row > 0 && layers == 1)
		glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, &prov_color[rows * 256]);

	glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void display_data::set_selected_province(sys::state& state, dcon::province_id prov_id) {
	std::vector<uint32_t> province_highlights(state.world.province_size() + 1, 0);
	state.current_scene.update_highlight_texture(state, province_highlights, prov_id);
	gen_prov_color_texture(textures[texture_province_highlight], province_highlights);
}

void display_data::set_province_color(std::vector<uint32_t> const& prov_color) {
	gen_prov_color_texture(texture_arrays[texture_array_province_color], prov_color, 2);
}

void add_drag_box_line(std::vector<screen_vertex>& drag_box_vertices, glm::vec2 pos1, glm::vec2 pos2, glm::vec2 size, bool vertical) {
	if(vertical) {
		pos1.y -= size.y;
		pos2.y += size.y;
		size.y = 0;
	} else {
		pos1.x -= size.x;
		pos2.x += size.x;
		size.x = 0;
	}
	drag_box_vertices.emplace_back(pos1.x + size.x, pos1.y - size.y);
	drag_box_vertices.emplace_back(pos1.x - size.x, pos1.y + size.y);
	drag_box_vertices.emplace_back(pos2.x - size.x, pos2.y + size.y);

	drag_box_vertices.emplace_back(pos2.x - size.x, pos2.y + size.y);
	drag_box_vertices.emplace_back(pos2.x + size.x, pos2.y - size.y);
	drag_box_vertices.emplace_back(pos1.x + size.x, pos1.y - size.y);
}

void display_data::set_drag_box(bool draw_box, glm::vec2 pos1, glm::vec2 pos2, glm::vec2 pixel_size) {
	drag_box_vertices.clear();
	if(!draw_box)
		return;

	if(pos1.x > pos2.x)
		std::swap(pos1.x, pos2.x);
	if(pos1.y > pos2.y)
		std::swap(pos1.y, pos2.y);

	glm::vec2 size = pixel_size;
	// Vertical lines
	add_drag_box_line(drag_box_vertices, { pos1.x, pos1.y }, { pos1.x, pos2.y }, size, true);
	add_drag_box_line(drag_box_vertices, { pos2.x, pos1.y }, { pos2.x, pos2.y }, size, true);

	// Horizontal lines
	add_drag_box_line(drag_box_vertices, { pos1.x, pos1.y }, { pos2.x, pos1.y }, size, false);
	add_drag_box_line(drag_box_vertices, { pos1.x, pos2.y }, { pos2.x, pos2.y }, size, false);

	glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_drag_box]);
	assert(!drag_box_vertices.empty());
	glBufferData(GL_ARRAY_BUFFER, sizeof(screen_vertex) * drag_box_vertices.size(), &drag_box_vertices[0], GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void add_arrow_to_buffer(std::vector<map::curved_line_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 prev_normal_dir, glm::vec2 next_normal_dir, float fill_progress, bool end_arrow, float size_x, float size_y) {
	constexpr float type_filled = 2.f;
	constexpr float type_unfilled = 0.f;
	constexpr float type_end = 3.f;
	glm::vec2 curr_dir = glm::normalize(end - start);
	start /= glm::vec2(size_x, size_y);
	end /= glm::vec2(size_x, size_y);

	if(fill_progress != 0) {
		if(fill_progress < 1.0f) {
			auto pos3 = glm::mix(start, end, fill_progress);
			auto midd_normal_dir = glm::vec2(-curr_dir.y, curr_dir.x);

			buffer.emplace_back(pos3, +midd_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_filled);//C
			buffer.emplace_back(pos3, -midd_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_filled);//D
			buffer.emplace_back(pos3, +midd_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_unfilled);//C
			buffer.emplace_back(pos3, -midd_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_unfilled);//D

			// Not filled - transition from "filled" to "unfilled"
			buffer.emplace_back(end, +next_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_unfilled);//C
			buffer.emplace_back(end, -next_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_unfilled);//D
		} else {
			// Not filled - transition from "filled" to "unfilled"
			buffer.emplace_back(end, +next_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_filled);//C
			buffer.emplace_back(end, -next_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_filled);//D
		}
	} else {
		// All unfilled!
		if(buffer.back().type_ == type_filled) {
			buffer.emplace_back(buffer[buffer.size() - 2]);//C
			buffer.emplace_back(buffer[buffer.size() - 2]);//D
			buffer[buffer.size() - 2].type_ = type_unfilled;
			buffer[buffer.size() - 1].type_ = type_unfilled;
		}
		buffer.emplace_back(end, +next_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_unfilled);//C
		buffer.emplace_back(end, -next_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_unfilled);//D
	}
	if(end_arrow) {
		if(buffer.back().type_ == type_filled) {
			buffer.emplace_back(buffer[buffer.size() - 2]);//C
			buffer.emplace_back(buffer[buffer.size() - 2]);//D
			buffer[buffer.size() - 2].type_ = type_unfilled;
			buffer[buffer.size() - 1].type_ = type_unfilled;
		}
		buffer.emplace_back(end, +next_normal_dir, -curr_dir, glm::vec2(1.0f, 0.0f), type_end);//C
		buffer.emplace_back(end, -next_normal_dir, -curr_dir, glm::vec2(1.0f, 1.0f), type_end);//D
	}
}

constexpr inline uint32_t default_num_b_segments = 16;
constexpr inline float control_point_length_factor = 0.3f;

void add_bezier_to_buffer(std::vector<map::curved_line_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 start_per, glm::vec2 end_per, float progress, bool last_curve, float size_x, float size_y, uint32_t num_b_segments) {
	auto control_point_length = glm::length(end - start) * control_point_length_factor;

	auto start_control_point = start_per * control_point_length + start;
	auto end_control_point = end_per * control_point_length + end;

	auto bpoint = [=](float t) {
		auto u = 1.0f - t;
		return 0.0f
			+ (u * u * u) * start
			+ (3.0f * u * u * t) * start_control_point
			+ (3.0f * u * t * t) * end_control_point
			+ (t * t * t) * end;
		};

	auto last_normal = glm::vec2(-start_per.y, start_per.x);
	glm::vec2 next_normal{ 0.0f, 0.0f };

	for(uint32_t i = 0; i < num_b_segments - 1; ++i) {
		auto t_start = float(i) / float(num_b_segments);
		auto t_end = float(i + 1) / float(num_b_segments);
		auto t_next = float(i + 2) / float(num_b_segments);

		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);
		auto next_point = bpoint(t_next);

		next_normal = glm::normalize(end_point - start_point) + glm::normalize(end_point - next_point);
		auto temp = glm::normalize(end_point - start_point);
		if(glm::length(next_normal) < 0.00001f) {
			next_normal = glm::normalize(glm::vec2(-temp.y, temp.x));
		} else {
			next_normal = glm::normalize(next_normal);
			if(glm::dot(glm::vec2(-temp.y, temp.x), next_normal) < 0) {
				next_normal = -next_normal;
			}
		}

		if(progress > 0.0f) {
			if(t_end <= progress) { // filled
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 1.0f, false, size_x, size_y);
			} else if(progress < t_start) { // empty
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 0.0f, false, size_x, size_y);
			} else {
				auto effective_progress = (progress - t_start) * float(num_b_segments);
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, effective_progress, false, size_x, size_y);
			}
		} else {
			add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 0.0f, false, size_x, size_y);
		}

		last_normal = next_normal;
	}
	{
		next_normal = glm::vec2(end_per.y, -end_per.x);
		auto t_start = float(num_b_segments - 1) / float(num_b_segments);
		auto t_end = 1.0f;
		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);

		if(progress > 0.0f) {
			if(t_end <= progress) { // filled
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 1.0f, last_curve, size_x, size_y);
			} else if(progress < t_start) { // empty
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 0.0f, last_curve, size_x, size_y);
			} else {
				auto effective_progress = (progress - t_start) * float(num_b_segments);
				add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, effective_progress, last_curve, size_x, size_y);
			}
		} else {
			add_arrow_to_buffer(buffer, start_point, end_point, last_normal, next_normal, 0.0f, last_curve, size_x, size_y);
		}
	}
}

void add_tl_segment_buffer(std::vector<map::textured_line_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 next_normal_dir, float size_x, float size_y, float& distance) {
	start /= glm::vec2(size_x, size_y);
	end /= glm::vec2(size_x, size_y);
	auto d = start - end;
	d.x *= 2.0f;
	distance += 0.5f * glm::length(d);
	buffer.emplace_back(textured_line_vertex{ end, +next_normal_dir, 0.0f, distance });//C
	buffer.emplace_back(textured_line_vertex{ end, -next_normal_dir, 1.0f, distance });//D
}

void add_tl_segment_buffer(std::vector<map::textured_line_with_width_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 next_normal_dir, float size_x, float size_y, float& distance, float width) {
	start /= glm::vec2(size_x, size_y);
	end /= glm::vec2(size_x, size_y);
	auto d = start - end;
	distance += glm::length(d);
	buffer.emplace_back(textured_line_with_width_vertex{ end, +next_normal_dir, 0.0f, distance, width});//C
	buffer.emplace_back(textured_line_with_width_vertex{ end, -next_normal_dir, 1.0f, distance, width});//D
}

void add_tl_bezier_to_buffer(std::vector<map::textured_line_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 start_per, glm::vec2 end_per, float progress, bool last_curve, float size_x, float size_y, uint32_t num_b_segments, float& distance) {
	auto control_point_length = glm::length(end - start) * control_point_length_factor;

	auto start_control_point = start_per * control_point_length + start;
	auto end_control_point = end_per * control_point_length + end;

	auto bpoint = [=](float t) {
		auto u = 1.0f - t;
		return 0.0f
			+ (u * u * u) * start
			+ (3.0f * u * u * t) * start_control_point
			+ (3.0f * u * t * t) * end_control_point
			+ (t * t * t) * end;
		};

	auto last_normal = glm::vec2(-start_per.y, start_per.x);
	glm::vec2 next_normal{ 0.0f, 0.0f };

	for(uint32_t i = 0; i < num_b_segments - 1; ++i) {
		auto t_start = float(i) / float(num_b_segments);
		auto t_end = float(i + 1) / float(num_b_segments);
		auto t_next = float(i + 2) / float(num_b_segments);

		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);
		auto next_point = bpoint(t_next);

		next_normal = glm::normalize(end_point - start_point) + glm::normalize(end_point - next_point);
		auto temp = glm::normalize(end_point - start_point);
		if(glm::length(next_normal) < 0.00001f) {
			next_normal = glm::normalize(glm::vec2(-temp.y, temp.x));
		} else {
			next_normal = glm::normalize(next_normal);
			if(glm::dot(glm::vec2(-temp.y, temp.x), next_normal) < 0) {
				next_normal = -next_normal;
			}
		}

		add_tl_segment_buffer(buffer, start_point, end_point, next_normal, size_x, size_y, distance);

		last_normal = next_normal;
	}
	{
		next_normal = glm::vec2(end_per.y, -end_per.x);
		auto t_start = float(num_b_segments - 1) / float(num_b_segments);
		auto t_end = 1.0f;
		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);

		add_tl_segment_buffer(buffer, start_point, end_point, next_normal, size_x, size_y, distance);
	}
}

void add_tl_bezier_to_buffer(std::vector<map::textured_line_with_width_vertex>& buffer, glm::vec2 start, glm::vec2 end, glm::vec2 start_tangent, glm::vec2 end_tangent, float progress, bool last_curve, float size_x, float size_y, uint32_t num_b_segments, float& distance, float width_start, float width_end) {
	auto control_point_length = glm::length(end - start) * control_point_length_factor * 0.4f;

	auto start_control_point = start_tangent * control_point_length + start;
	auto end_control_point = -end_tangent * control_point_length + end;

	auto bpoint = [=](float t) {
		auto u = 1.0f - t;
		return 0.0f
			+ (u * u * u) * start
			+ (3.0f * u * u * t) * start_control_point
			+ (3.0f * u * t * t) * end_control_point
			+ (t * t * t) * end;
		};

	auto last_normal = glm::vec2(-start_tangent.y, start_tangent.x);
	glm::vec2 current_normal{ 0.0f, 0.0f };

	for(uint32_t i = 0; i < num_b_segments - 1; ++i) {
		auto t_start = float(i) / float(num_b_segments);
		auto t_end = float(i + 1) / float(num_b_segments);
		auto t_next = float(i + 2) / float(num_b_segments);

		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);
		auto next_point = bpoint(t_next);

		auto tangent_part_1 = glm::normalize(end_point - start_point);
		auto tangent_part_2 = glm::normalize(next_point - end_point);
		auto current_tangent = glm::normalize(tangent_part_1 + tangent_part_2);

		current_normal = glm::vec2(-current_tangent.y, current_tangent.x);

		auto width = t_start * width_end + (1.f - t_start) * width_start;

		if(width != width_end) {
			auto help = true;
		}

		add_tl_segment_buffer(buffer, start_point, end_point, current_normal, size_x, size_y, distance, width);

		last_normal = current_normal;
	}
	{
		current_normal = glm::vec2(-end_tangent.y, end_tangent.x);
		auto t_start = float(num_b_segments - 1) / float(num_b_segments);
		auto t_end = 1.0f;
		auto start_point = bpoint(t_start);
		auto end_point = bpoint(t_end);
		auto width = t_start * width_end + (1.f - t_start) * width_start;

		add_tl_segment_buffer(buffer, start_point, end_point, current_normal, size_x, size_y, distance, width);
	}
}

glm::vec2 put_in_local(glm::vec2 new_point, glm::vec2 base_point, float size_x) {
	auto uadjx = std::abs(new_point.x - base_point.x);
	auto ladjx = std::abs(new_point.x - size_x - base_point.x);
	auto radjx = std::abs(new_point.x + size_x - base_point.x);
	if(uadjx < ladjx) {
		return uadjx < radjx ? new_point : glm::vec2{ new_point.x + size_x, new_point.y };
	} else {
		return ladjx < radjx ? glm::vec2{ new_point.x - size_x, new_point.y } : glm::vec2{ new_point.x + size_x, new_point.y };
	}
}

void make_navy_path(sys::state& state, std::vector<map::curved_line_vertex>& buffer, dcon::navy_id selected_navy, float size_x, float size_y) {
	auto path = state.world.navy_get_path(selected_navy);
	if(auto ps = path.size(); ps > 0) {
		auto progress = military::fractional_distance_covered(state, selected_navy);

		glm::vec2 current_pos = duplicates::get_navy_location(state, state.world.navy_get_location_from_navy_location(selected_navy));
		glm::vec2 next_pos = put_in_local(duplicates::get_navy_location(state, path[ps - 1]), current_pos, size_x);
		glm::vec2 prev_perpendicular = glm::normalize(next_pos - current_pos);

		auto start_normal = glm::vec2(-prev_perpendicular.y, prev_perpendicular.x);
		auto norm_pos = current_pos / glm::vec2(size_x, size_y);
		
		buffer.emplace_back(norm_pos, +start_normal, glm::vec2{ 0,0 }, glm::vec2(0.0f, 0.0f), progress > 0.0f ? 2.0f : 0.0f);
		buffer.emplace_back(norm_pos, -start_normal, glm::vec2{ 0,0 }, glm::vec2(0.0f, 1.0f), progress > 0.0f ? 2.0f : 0.0f);
		for(auto i = ps; i-- > 0;) {
			glm::vec2 next_perpendicular{ 0.0f, 0.0f };
			next_pos = put_in_local(duplicates::get_navy_location(state, path[i]), current_pos, size_x);

			if(i > 0) {
				glm::vec2 next_next_pos = put_in_local(duplicates::get_navy_location(state, path[i - 1]), next_pos, size_x);
				glm::vec2 a_per = glm::normalize(next_pos - current_pos);
				glm::vec2 b_per = glm::normalize(next_pos - next_next_pos);
				glm::vec2 temp = a_per + b_per;
				if(glm::length(temp) < 0.00001f) {
					next_perpendicular = -a_per;
				} else {
					next_perpendicular = glm::normalize(glm::vec2{ -temp.y, temp.x });
					if(glm::dot(a_per, -next_perpendicular) < glm::dot(a_per, next_perpendicular)) {
						next_perpendicular *= -1.0f;
					}
				}
			} else {
				next_perpendicular = glm::normalize(current_pos - next_pos);
			}

			add_bezier_to_buffer(buffer, current_pos, next_pos, prev_perpendicular, next_perpendicular, i == ps - 1 ? progress : 0.0f, i == 0, size_x, size_y, default_num_b_segments);

			prev_perpendicular = -1.0f * next_perpendicular;
			current_pos = duplicates::get_navy_location(state, path[i]);
		}
	}
}


void make_army_path(sys::state& state, std::vector<map::curved_line_vertex>& buffer, dcon::army_id selected_army, float size_x, float size_y) {
	auto path = state.world.army_get_path(selected_army);
	if(auto ps = path.size(); ps > 0) {
		auto progress = military::fractional_distance_covered(state, selected_army);

		glm::vec2 current_pos = duplicates::get_army_location(state, state.world.army_get_location_from_army_location(selected_army));
		glm::vec2 next_pos = put_in_local(duplicates::get_army_location(state, path[ps - 1]), current_pos, size_x);
		glm::vec2 prev_perpendicular = glm::normalize(next_pos - current_pos);

		auto start_normal = glm::vec2(-prev_perpendicular.y, prev_perpendicular.x);
		auto norm_pos = current_pos / glm::vec2(size_x, size_y);

		buffer.emplace_back(norm_pos, +start_normal, glm::vec2{0,0}, glm::vec2(0.0f, 0.0f), progress > 0.0f ? 2.0f : 0.0f);
		buffer.emplace_back(norm_pos, -start_normal, glm::vec2{ 0,0 }, glm::vec2(0.0f, 1.0f), progress > 0.0f ? 2.0f : 0.0f);
		for(auto i = ps; i-- > 0;) {
			glm::vec2 next_perpendicular{ 0.0f, 0.0f };
			next_pos = put_in_local(duplicates::get_army_location(state, path[i]), current_pos, size_x);

			if(i > 0) {
				glm::vec2 next_next_pos = put_in_local(duplicates::get_army_location(state, path[i - 1]), next_pos, size_x);
				glm::vec2 a_per = glm::normalize(next_pos - current_pos);
				glm::vec2 b_per = glm::normalize(next_pos - next_next_pos);
				glm::vec2 temp = a_per + b_per;
				if(glm::length(temp) < 0.00001f) {
					next_perpendicular = -a_per;
				} else {
					next_perpendicular = glm::normalize(glm::vec2{ -temp.y, temp.x });
					if(glm::dot(a_per, -next_perpendicular) < glm::dot(a_per, next_perpendicular)) {
						next_perpendicular *= -1.0f;
					}
				}
			} else {
				next_perpendicular = glm::normalize(current_pos - next_pos);
			}

			add_bezier_to_buffer(buffer, current_pos, next_pos, prev_perpendicular, next_perpendicular, i == ps - 1 ? progress : 0.0f, i == 0, size_x, size_y, default_num_b_segments);

			prev_perpendicular = -1.0f * next_perpendicular;
			current_pos = duplicates::get_army_location(state, path[i]);
		}
	}
}

void create_railroad_connection(sys::state& state, std::vector<glm::vec2>& railroad, dcon::province_id p1, dcon::province_id p2) {
	auto const m1 = state.world.province_get_mid_point(p1);
	auto const m2 = state.world.province_get_mid_point(p2);
	railroad.emplace_back(m1);
	//
	auto mid = ((m1 + m2) / glm::vec2(2.f, 2.f));
	const auto rp = rng::get_random(state, p1.index(), p2.index() ^ p1.index());
	const float rf = float(rng::reduce(uint32_t(rp), 8192)) / (8192.f * 0.25f);
	auto const perpendicular = glm::normalize(m2 - m1) * glm::vec2(rf, rf);
	railroad.emplace_back(mid + glm::vec2(-perpendicular.y, perpendicular.x));
}

bool get_provinces_part_of_rr_path(sys::state& state, std::vector<bool>& visited_adj, std::vector<bool>& visited_prov, std::vector<dcon::province_id>& provinces, dcon::province_id p) {
	if(state.world.province_get_building_level(p, uint8_t(economy::province_building_type::railroad)) == 0)
		return false;
	if(visited_prov[p.index()])
		return false;
	visited_prov[p.index()] = true;
	provinces.push_back(p);

	std::vector<dcon::province_adjacency_id> valid_adj;
	for(const auto adj : state.world.province_get_province_adjacency_as_connected_provinces(p)) {
		auto const pa = adj.get_connected_provinces(adj.get_connected_provinces(0) == p ? 1 : 0);
		if(pa.get_building_level(uint8_t(economy::province_building_type::railroad)) == 0
			|| visited_prov[pa.id.index()])
			continue;
		// Do not display railroads if it's a strait OR an impassable land border!
		if((adj.get_type() & province::border::impassible_bit) != 0
			|| (adj.get_type() & province::border::non_adjacent_bit) != 0)
			continue;
		valid_adj.push_back(adj.id);
	}
	std::sort(valid_adj.begin(), valid_adj.end(), [&](auto const a, auto const b) -> bool {
		auto const ad = state.world.province_adjacency_get_distance(a);
		auto const bd = state.world.province_adjacency_get_distance(b);
		return ad < bd;
	});
	for(const auto a : valid_adj) {
		auto const adj = dcon::fatten(state.world, a);
		auto const pa = adj.get_connected_provinces(adj.get_connected_provinces(0) == p ? 1 : 0);
		if(get_provinces_part_of_rr_path(state, visited_adj, visited_prov, provinces, pa.id)) {
			visited_adj[adj.id.index()] = true;
			break;
		}
	}
	return true;
}

void display_data::update_railroad_paths(sys::state& state) {
	// Create paths for the main railroad sections
	std::vector<bool> visited_prov(state.world.province_size() + 1, false);
	std::vector<bool> rr_ends(state.world.province_size() + 1, false);
	std::vector<bool> visited_adj(state.world.province_adjacency_size() + 1, false);
	std::vector<std::vector<glm::vec2>> railroads;
	for(const auto p : state.world.in_province) {
		std::vector<dcon::province_id> provinces;
		if(get_provinces_part_of_rr_path(state, visited_adj, visited_prov, provinces, p)) {
			if(provinces.size() > 1) {
				std::vector<glm::vec2> railroad;
				for(uint32_t i = 0; i < uint32_t(provinces.size() - 1); i++)
					create_railroad_connection(state, railroad, provinces[i], provinces[i + 1]);
				railroad.emplace_back(state.world.province_get_mid_point(provinces.back()));
				assert(!railroad.empty());
				railroads.push_back(railroad);
				rr_ends[provinces.front().index()] = true;
				rr_ends[provinces.back().index()] = true;
			}
		}
	}

	// Populate paths with railroads - only account provinces that have been visited
	// but not the adjacencies
	for(const auto p1 : state.world.in_province) {
		if(visited_prov[p1.id.index()]) {
			auto const p1_level = p1.get_building_level(uint8_t(economy::province_building_type::railroad));
			auto admin_efficiency = province::state_admin_efficiency(state, p1.get_state_membership());
			auto max_adj = std::max<uint32_t>(uint32_t(admin_efficiency * 2.75f), rr_ends[p1.id.index()] ? 3 : 1);
			std::vector<dcon::province_adjacency_id> valid_adj;
			for(const auto adj : p1.get_province_adjacency_as_connected_provinces()) {
				if(max_adj == 0)
					break;
				auto p2 = adj.get_connected_provinces(adj.get_connected_provinces(0) == p1.id ? 1 : 0);
				if(p2.get_building_level(uint8_t(economy::province_building_type::railroad)) == 0)
					continue;
				max_adj--;
				if(visited_adj[adj.id.index()])
					continue;
				if(rr_ends[p1.id.index()] != rr_ends[p2.id.index()]
				&& rr_ends[p1.id.index()] == false)
					continue;
				visited_adj[adj.id.index()] = true;
				valid_adj.push_back(adj.id);
			}
			std::sort(valid_adj.begin(), valid_adj.end(), [&](auto const a, auto const b) -> bool {
				auto const ad = state.world.province_adjacency_get_distance(a);
				auto const bd = state.world.province_adjacency_get_distance(b);
				return ad < bd;
			});
			for(const auto a : valid_adj) {
				auto const adj = dcon::fatten(state.world, a);
				auto const p2 = adj.get_connected_provinces(adj.get_connected_provinces(0) == p1.id ? 1 : 0);
				//
				std::vector<glm::vec2> railroad;
				create_railroad_connection(state, railroad, p1.id, p2.id);
				railroad.emplace_back(state.world.province_get_mid_point(p2.id));
				assert(!railroad.empty());
				railroads.push_back(railroad);
			}
		}
	}

	railroad_vertices.clear();
	railroad_starts.clear();
	railroad_counts.clear();
	for(const auto& railroad : railroads) {
		railroad_starts.push_back(GLint(railroad_vertices.size()));
		glm::vec2 current_pos = railroad.back();
		glm::vec2 next_pos = put_in_local(railroad[railroad.size() - 2], current_pos, float(size_x));
		glm::vec2 prev_perpendicular = glm::normalize(next_pos - current_pos);
		auto start_normal = glm::vec2(-prev_perpendicular.y, prev_perpendicular.x);
		auto norm_pos = current_pos / glm::vec2(size_x, size_y);
		railroad_vertices.emplace_back(textured_line_vertex{ norm_pos, +start_normal, 0.0f, 0.f });//C
		railroad_vertices.emplace_back(textured_line_vertex{ norm_pos, -start_normal, 1.0f, 0.f });//D
		float distance = 0.0f;
		for(auto i = railroad.size() - 1; i-- > 0;) {
			glm::vec2 next_perpendicular{ 0.0f, 0.0f };
			next_pos = put_in_local(railroad[i], current_pos, float(size_x));
			if(i > 0) {
				glm::vec2 next_next_pos = put_in_local(railroad[i - 1], next_pos, float(size_x));
				glm::vec2 a_per = glm::normalize(next_pos - current_pos);
				glm::vec2 b_per = glm::normalize(next_pos - next_next_pos);
				glm::vec2 temp = a_per + b_per;
				if(glm::length(temp) < 0.00001f) {
					next_perpendicular = -a_per;
				} else {
					next_perpendicular = glm::normalize(glm::vec2{ -temp.y, temp.x });
					if(glm::dot(a_per, -next_perpendicular) < glm::dot(a_per, next_perpendicular))
						next_perpendicular *= -1.0f;
				}
			} else {
				next_perpendicular = glm::normalize(current_pos - next_pos);
			}
			add_tl_bezier_to_buffer(railroad_vertices, current_pos, next_pos, prev_perpendicular, next_perpendicular, 0.0f, false, float(size_x), float(size_y), default_num_b_segments, distance);
			prev_perpendicular = -1.0f * next_perpendicular;
			current_pos = railroad[i];
		}
		railroad_counts.push_back(GLsizei(railroad_vertices.size() - railroad_starts.back()));
		assert(railroad_counts.back() > 1);
	}
	assert(railroad_counts.size() == railroad_starts.size());

	if(!railroad_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_railroad]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(textured_line_vertex) * railroad_vertices.size(), railroad_vertices.data(), GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
}

void display_data::load_map_bitmap_font(sys::state& state) {
	bitmap_font.load_attempted = true;
	auto fonts = simple_fs::open_directory(simple_fs::get_root(state.common_fs), NATIVE("gfx/fonts"));
	auto description = simple_fs::open_file(fonts, NATIVE("mapfont_56.fnt"));
	auto picture = simple_fs::open_file(fonts, NATIVE("mapfont_56.tga"));
	if(!description || !picture)
		return;
	auto content = simple_fs::view_contents(*description);
	std::string_view text(content.data, content.file_size);
	auto field = [](std::string_view line, std::string_view key) {
		auto const at = line.find(key);
		return at == std::string_view::npos ? 0.f : std::strtof(std::string(line.substr(at + key.size(), 12)).c_str(), nullptr);
	};
	while(!text.empty()) {
		auto const end = text.find('\n');
		auto const line = text.substr(0, end);
		if(line.starts_with("common ")) {
			bitmap_font.scale_w = std::max(1.f, field(line, " scaleW="));
			bitmap_font.scale_h = std::max(1.f, field(line, " scaleH="));
		} else if(line.starts_with("char ")) {
			map_bitmap_font::glyph g;
			g.x = field(line, " x=");
			g.y = field(line, " y=");
			g.width = field(line, " width=");
			g.height = field(line, " height=");
			g.x_offset = field(line, " xoffset=");
			g.y_offset = field(line, " yoffset=");
			g.advance = field(line, " xadvance=");
			bitmap_font.glyphs.insert_or_assign(uint32_t(field(line, " id=")), g);
		} else if(line.starts_with("kerning ")) {
			bitmap_font.kerning.insert_or_assign((uint32_t(field(line, " first=")) << 16) | uint32_t(field(line, " second=")), field(line, " amount="));
		}
		if(end == std::string_view::npos)
			break;
		text.remove_prefix(end + 1);
	}
	if(auto const h = bitmap_font.glyphs.find(uint32_t('H')); h != bitmap_font.glyphs.end() && h->second.height > 0.f) {
		bitmap_font.cap_top = h->second.y_offset;
		bitmap_font.cap_height = h->second.height;
	}
	auto image = ogl::load_stb_image(*picture);
	if(!image.data || image.size_x <= 0 || image.size_y <= 0)
		return;
	glGenTextures(1, &bitmap_font.texture);
	glBindTexture(GL_TEXTURE_2D, bitmap_font.texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.size_x, image.size_y, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data);
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
}

// Upper-case UTF-8 text as ids of the (Windows-1252) bitmap font; empty when the
// font cannot show it, for example in a Cyrillic or Chinese localisation.
static std::vector<uint32_t> bitmap_label_ids(map_bitmap_font const& font, std::string_view name) {
	std::vector<uint32_t> ids;
	for(size_t i = 0; i < name.size();) {
		auto const lead = uint8_t(name[i]);
		int const extra = lead < 0x80 ? 0 : (lead >> 5) == 6 ? 1 : (lead >> 4) == 14 ? 2 : (lead >> 3) == 30 ? 3 : -1;
		if(extra < 0 || i + size_t(extra) >= name.size())
			return {};
		uint32_t code = extra == 0 ? lead : lead & (0x3F >> extra);
		for(int k = 1; k <= extra; ++k)
			code = (code << 6) | (uint8_t(name[i + size_t(k)]) & 0x3F);
		i += size_t(extra) + 1;
		if((code >= 'a' && code <= 'z') || (code >= 0xE0 && code <= 0xFE && code != 0xF7))
			code -= 32;
		switch(code) {
		case 0xA0: case 0x202F: code = ' '; break;
		case 0x152: case 0x153: code = 140; break;
		case 0x160: case 0x161: code = 138; break;
		case 0x17D: case 0x17E: code = 142; break;
		case 0x178: case 0xFF: code = 159; break;
		case 0x2018: code = 145; break;
		case 0x2019: code = 146; break;
		case 0x2013: code = 150; break;
		case 0x2014: code = 151; break;
		default: break;
		}
		if(!font.glyphs.contains(code))
			return {};
		ids.push_back(code);
	}
	return ids;
}

void display_data::set_country_labels(sys::state& state, std::vector<country_label> const& labels) {
	text_line_vertices.clear();
	text_line_texture_per_quad.clear();
	if(!bitmap_font.load_attempted)
		load_map_bitmap_font(state);
	auto& f = state.font_collection.get_font(state, text::font_selection::map_font);
	bool const no_spacing = bool(state.world.locale_get_prevent_letterspace(state.font_collection.get_current_locale()));
	auto const map_size = glm::vec2(float(size_x), float(size_y));

	for(auto const& label : labels) {
		struct placed_glyph {
			float offset = 0.f; // left edge of the advance box, in cap heights
			float advance = 0.f;
			uint32_t id = 0;
			bool visible = true;
		};
		std::vector<placed_glyph> line;
		float natural = 0.f; // in cap heights
		auto const ids = bitmap_font.texture ? bitmap_label_ids(bitmap_font, label.name) : std::vector<uint32_t>{};
		bool const use_bitmap = !ids.empty();
		std::optional<text::stored_glyphs> shaped;
		constexpr float sdf_cap = 0.66f; // cap height of the scalable font in ems
		if(use_bitmap) {
			for(size_t i = 0; i < ids.size(); ++i) {
				if(i > 0)
					if(auto const k = bitmap_font.kerning.find((ids[i - 1] << 16) | ids[i]); k != bitmap_font.kerning.end())
						natural += k->second / bitmap_font.cap_height;
				auto const& g = bitmap_font.glyphs.find(ids[i])->second;
				line.push_back({ natural, g.advance / bitmap_font.cap_height, ids[i], g.height > 0.f });
				natural += g.advance / bitmap_font.cap_height;
			}
		} else {
			shaped.emplace(state, text::font_selection::map_font, label.name);
			for(size_t i = 0; i < shaped->glyph_info.size(); ++i) {
				float const advance = float(shaped->glyph_info[i].x_advance) / (float((1 << 6) * text::magnification_factor)) / 64.f / sdf_cap;
				line.push_back({ natural, advance, uint32_t(i), shaped->glyph_info[i].codepoint != FT_Get_Char_Index(f.font_face, ' ') });
				natural += advance;
			}
		}
		if(line.empty() || natural <= 0.f)
			continue;
		float const cap = std::min(label.max_cap, label.length / (natural * 1.1f));
		if(!(cap >= label.min_cap))
			continue;
		float const spacing = (line.size() > 1 && !no_spacing)
			? std::clamp((label.length - natural * cap) / float(line.size() - 1), 0.f, 0.75f * cap) : 0.f;
		float const total = natural * cap + spacing * float(line.size() - 1);
		// Same fade and depth behaviour as before: thickness encodes the text size.
		float const thickness = cap / (0.33f * 2.f * float(size_x));
		float const unit = thickness * float(size_y); // map pixels per quad unit
		glm::vec2 const across(-label.axis.y, label.axis.x);

		auto curve_at = [&](float u) {
			float const x = u / label.spread;
			return label.curve.x + label.curve.y * x + label.curve.z * x * x;
		};
		auto slope_at = [&](float u) { return (label.curve.y + 2.f * label.curve.z * u / label.spread) / label.spread; };
		// Advance along the curve by arc length, centred on the run.
		auto walk = [&](float u, float distance) {
			float const sign = distance < 0.f ? -1.f : 1.f;
			float remaining = std::abs(distance);
			while(remaining > 0.f) {
				float const part = std::min(remaining, 1.f);
				u += sign * part / std::sqrt(1.f + slope_at(u) * slope_at(u));
				remaining -= part;
			}
			return u;
		};
		float cursor = walk(label.middle, -total * 0.5f);
		float travelled = 0.f;
		for(size_t i = 0; i < line.size(); ++i) {
			float const target = (line[i].offset + line[i].advance * 0.5f) * cap + spacing * float(i);
			cursor = walk(cursor, target - travelled);
			travelled = target;
			if(!line[i].visible)
				continue;
			float const slope = slope_at(cursor);
			auto const tangent = glm::normalize(label.axis + across * slope);
			auto const up = glm::vec2(-tangent.y, tangent.x);
			auto const anchor = label.center + label.axis * cursor + across * curve_at(cursor); // middle of the capitals

			glm::vec2 quad_center(0.f); // from the anchor: along, up (map pixels)
			glm::vec2 quad_half(0.f);
			glm::vec4 uv(0.f);
			float type = -1.f;
			GLuint texture = bitmap_font.texture;
			if(use_bitmap) {
				auto const& g = bitmap_font.glyphs.find(line[i].id)->second;
				float const scale = cap / bitmap_font.cap_height;
				quad_half = glm::vec2(g.width, g.height) * 0.5f * scale;
				quad_center.x = (g.x_offset + g.width * 0.5f - g.advance * 0.5f) * scale;
				quad_center.y = (bitmap_font.cap_top + bitmap_font.cap_height * 0.5f - g.y_offset - g.height * 0.5f) * scale;
				uv = glm::vec4(g.x / bitmap_font.scale_w, g.y / bitmap_font.scale_h, (g.x + g.width) / bitmap_font.scale_w, (g.y + g.height) / bitmap_font.scale_h);
			} else {
				auto const& info = shaped->glyph_info[line[i].id];
				auto const gso = f.glyph_positions[info.codepoint];
				float const em = cap / sdf_cap;
				float const gx = (float(info.x_offset) / (float((1 << 6) * text::magnification_factor)) + float(gso.x)) / 64.f;
				float const gy = -(float(gso.y) - float(info.y_offset) / (float((1 << 6) * text::magnification_factor))) / 64.f;
				quad_half = glm::vec2(em * 0.5f);
				quad_center = glm::vec2((1.f + 2.f * gx) * em * 0.5f - line[i].advance * cap * 0.5f, -(1.5f - 2.f * gy) * em * 0.5f + em * 0.25f);
				float const cell = 1.f / 8.f;
				uv.x = float(gso.texture_slot & 7) * cell;
				uv.y = float((gso.texture_slot & 63) >> 3) * cell;
				uv.z = uv.x + cell;
				uv.w = uv.y + cell;
				type = float((gso.texture_slot >> 6) % text::max_texture_layers);
				texture = f.textures[gso.texture_slot >> 6];
			}
			auto const position = (anchor + tangent * quad_center.x + up * quad_center.y) / map_size;
			auto const half = quad_half / unit;
			auto corner = [&](float x, float y) {
				text_line_vertices.emplace_back(position, glm::vec2(x * half.x, y * half.y), tangent,
					glm::vec3(x < 0.f ? uv.x : uv.z, y > 0.f ? uv.y : uv.w, type), thickness);
			};
			corner(-1.f, 1.f);
			corner(-1.f, -1.f);
			corner(1.f, -1.f);
			corner(1.f, -1.f);
			corner(1.f, 1.f);
			corner(-1.f, 1.f);
			text_line_texture_per_quad.emplace_back(texture);
		}
	}
	if(text_line_vertices.size() > 0) {
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_text_line]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(text_line_vertex) * text_line_vertices.size(), &text_line_vertices[0], GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
}

void display_data::set_province_text_lines(sys::state& state, std::vector<text_line_generator_data> const& data) {
	province_text_line_vertices.clear();
	const auto map_x_scaling = float(size_x) / float(size_y);
	auto& f = state.font_collection.get_font(state, text::font_selection::map_font);
	
	for(const auto& e : data) {
		// omit invalid, nan or infinite coefficients
		if(!std::isfinite(e.coeff[0]) || !std::isfinite(e.coeff[1]) || !std::isfinite(e.coeff[2]) || !std::isfinite(e.coeff[3]))
			continue;

		auto effective_ratio = e.ratio.x * map_x_scaling / e.ratio.y;

		float text_length = f.text_extent(state, e.text, 0, uint32_t(e.text.glyph_info.size()), 1);
		assert(std::isfinite(text_length) && text_length != 0.f);
		// y = a + bx + cx^2 + dx^3
		// y = mo[0] + mo[1] * x + mo[2] * x * x + mo[3] * x * x * x
		auto poly_fn = [&](float x) {
			return e.coeff[0] + e.coeff[1] * x + e.coeff[2] * x * x + e.coeff[3] * x * x * x;
			};
		float x_step = (1.f / float(e.text.glyph_info.size() * 32.f));
		float curve_length = 0.f; //width of whole string polynomial
		for(float x = 0.f; x <= 1.f; x += x_step)
			curve_length += 2.0f * glm::length(glm::vec2(x_step * e.ratio.x, (poly_fn(x) - poly_fn(x + x_step)) * e.ratio.y));

		float size = (curve_length / text_length) * 0.85f;
		if(size > 200.0f) {
			size = 200.0f + (size - 200.0f) * 0.5f;
		}
		auto real_text_size = size / (size_x * 2.0f);
		float margin = (curve_length - text_length * size) / 2.0f;
		float x = 0.f;
		for(float accumulated_length = 0.f; ; x += x_step) {
			auto added_distance = 2.0f * glm::length(glm::vec2(x_step * e.ratio.x, (poly_fn(x) - poly_fn(x + x_step)) * e.ratio.y));
			if(accumulated_length + added_distance >= margin) {
				x += x_step * (margin - accumulated_length) / added_distance;
				break;
			}
			accumulated_length += added_distance;
		}

		unsigned int glyph_count = uint32_t(e.text.glyph_info.size());
		for(unsigned int i = 0; i < glyph_count; i++) {
			hb_codepoint_t glyphid = e.text.glyph_info[i].codepoint;
			auto gso = f.glyph_positions[glyphid];
			float x_advance = float(gso.x_advance);
			float x_offset = float(e.text.glyph_info[i].x_offset) / 4.f + float(gso.x);
			float y_offset = float(gso.y) - float(e.text.glyph_info[i].y_offset) / 4.f;
			if(glyphid != FT_Get_Char_Index(f.font_face, ' ')) {
				// Add up baseline and kerning offsets
				glm::vec2 glyph_positions{ x_offset / 64.f, -y_offset / 64.f };
				auto dpoly_fn = [&](float x) {
					// y = a + 1bx^1 + 1cx^2 + 1dx^3
					// y = 0 + 1bx^0 + 2cx^1 + 3dx^2
					return e.coeff[1] + 2.f * e.coeff[2] * x + 3.f * e.coeff[3] * x * x;
				};
				glm::vec2 curr_dir = glm::normalize(glm::vec2(effective_ratio, dpoly_fn(x)));
				glm::vec2 curr_normal_dir = glm::vec2(-curr_dir.y, curr_dir.x);
				curr_dir.x *= 0.5f;
				curr_normal_dir.x *= 0.5f;

				glm::vec2 shader_direction = glm::normalize(glm::vec2(e.ratio.x, dpoly_fn(x) * e.ratio.y));

				auto p0 = glm::vec2(x, poly_fn(x)) * e.ratio + e.basis;
				p0 /= glm::vec2(size_x, size_y); // Rescale the coordinate to 0-1
				p0 -= (1.5f - 2.f * glyph_positions.y) * curr_normal_dir * real_text_size;
				p0 += (1.0f + 2.f * glyph_positions.x) * curr_dir * real_text_size;

				float type = float((gso.texture_slot >> 6) % text::max_texture_layers);
				float step = 1.f / 8.f;
				float tx = float(gso.texture_slot & 7) * step;
				float ty = float((gso.texture_slot & 63) >> 3) * step;

				province_text_line_vertices.emplace_back(p0, glm::vec2(-1, 1), shader_direction, glm::vec3(tx, ty, type), real_text_size);
				province_text_line_vertices.emplace_back(p0, glm::vec2(-1, -1), shader_direction, glm::vec3(tx, ty + step, type), real_text_size);
				province_text_line_vertices.emplace_back(p0, glm::vec2(1, -1), shader_direction, glm::vec3(tx + step, ty + step, type), real_text_size);

				province_text_line_vertices.emplace_back(p0, glm::vec2(1, -1), shader_direction, glm::vec3(tx + step, ty + step, type), real_text_size);
				province_text_line_vertices.emplace_back(p0, glm::vec2(1, 1), shader_direction, glm::vec3(tx + step, ty, type), real_text_size);
				province_text_line_vertices.emplace_back(p0, glm::vec2(-1, 1), shader_direction, glm::vec3(tx, ty, type), real_text_size);
			}
			float glyph_advance = x_advance * size / 64.f;
			for(float glyph_length = 0.f; ; x += x_step) {
				auto added_distance = 2.0f * glm::length(glm::vec2(x_step * e.ratio.x, (poly_fn(x) - poly_fn(x + x_step)) * e.ratio.y));
				if(glyph_length + added_distance >= glyph_advance) {
					x += x_step * (glyph_advance - glyph_length) / added_distance;
					break;
				}
				glyph_length += added_distance;
			}
		}
	}
	if(province_text_line_vertices.size() > 0) {
		glBindBuffer(GL_ARRAY_BUFFER, vbo_array[vo_province_text_line]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(text_line_vertex) * province_text_line_vertices.size(), &province_text_line_vertices[0], GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
}

GLuint load_dds_texture(simple_fs::directory const& dir, native_string_view file_name, int soil_flags = ogl::SOIL_FLAG_TEXTURE_REPEATS) {
	auto file = simple_fs::open_file(dir, file_name);
	if(!bool(file)) {
		auto full_message = std::string("Can't load DDS file ") + simple_fs::native_to_utf8(file_name) + "\n";
#ifdef _WIN64
		OutputDebugStringA(full_message.c_str());
#else
		std::fprintf(stderr, "%s", full_message.c_str());
#endif
		return 0;
	}
	auto content = simple_fs::view_contents(*file);
	uint32_t size_x, size_y;
	uint8_t const* data = (uint8_t const*)(content.data);
	return ogl::SOIL_direct_load_DDS_from_memory(data, content.file_size, size_x, size_y, soil_flags);
}

emfx::xac_pp_actor_material_layer get_diffuse_layer(emfx::xac_pp_actor_material const& mat) {
	for(const auto& layer : mat.layers) {
		if(layer.map_type == emfx::xac_pp_material_map_type::diffuse) {
			return layer;
		}
	}
	for(const auto& layer : mat.layers) {
		if(strstr(layer.texture.c_str(), "spec") == NULL) {
			return layer;
		}
	}
	return mat.layers.empty()
		? emfx::xac_pp_actor_material_layer{}
		: mat.layers[0];
}

void load_static_meshes(sys::state& state) {
#if 1
	// Victoria II stores actor declarations as a shallow list of EMFXActorType
	// groups. Brace matching keeps this resilient to spacing and mod/DLC order.
	auto load_avatar_definitions = [&](std::optional<simple_fs::file> file, bool keep_existing) {
		if(!file) return;
		auto content = simple_fs::view_contents(*file);
		std::string_view source(content.data, content.file_size);
		auto quoted_value = [](std::string_view group, std::string_view key) -> std::string {
			auto at = group.find(key);
			if(at == std::string_view::npos) return {};
			at = group.find('=', at + key.size());
			if(at == std::string_view::npos) return {};
			auto first = group.find('"', at + 1);
			if(first == std::string_view::npos) return {};
			auto last = group.find('"', first + 1);
			return last == std::string_view::npos ? std::string{} : std::string(group.substr(first + 1, last - first - 1));
		};
		auto numeric_value = [](std::string_view group, std::string_view key, float fallback) {
			auto at = group.find(key);
			if(at == std::string_view::npos) return fallback;
			at = group.find('=', at + key.size());
			if(at == std::string_view::npos) return fallback;
			std::string value(group.substr(at + 1));
			char* end = nullptr;
			auto const parsed = std::strtof(value.c_str(), &end);
			return end == value.c_str() || !std::isfinite(parsed) || parsed <= 0.f ? fallback : parsed;
		};
		for(size_t cursor = 0; ; ) {
			auto actor = source.find("EMFXActorType", cursor);
			if(actor == std::string_view::npos) break;
			auto open = source.find('{', actor);
			if(open == std::string_view::npos) break;
			int depth = 1;
			size_t close = open + 1;
			for(; close < source.size() && depth; ++close) {
				if(source[close] == '{') ++depth;
				else if(source[close] == '}') --depth;
			}
			if(depth) break;
			auto group = source.substr(open + 1, close - open - 2);
			display_data::avatar_actor_definition definition;
			definition.name = quoted_value(group, "name");
			definition.actor_file = quoted_value(group, "actorfile");
			definition.idle_file = quoted_value(group, "idle");
			definition.move_file = quoted_value(group, "move");
			definition.attack_file = quoted_value(group, "attack");
			definition.scale = numeric_value(group, "scale", definition.scale);
			// Keep all attachment blocks.  A shallow `find("attach")` only kept
			// InfantryShadowblob and discarded legitimate equipment such as the
			// Zulu spear.  The same brace matching used for actor blocks makes this
			// robust to whitespace and to mod-added attachment fields.
			for(size_t attach_cursor = 0; ; ) {
				auto attach = group.find("attach", attach_cursor);
				if(attach == std::string_view::npos) break;
				auto attach_open = group.find('{', attach + 6);
				if(attach_open == std::string_view::npos) break;
				int attach_depth = 1;
				size_t attach_close = attach_open + 1;
				for(; attach_close < group.size() && attach_depth; ++attach_close) {
					if(group[attach_close] == '{') ++attach_depth;
					else if(group[attach_close] == '}') --attach_depth;
				}
				if(attach_depth) break;
				auto attach_group = group.substr(attach_open + 1, attach_close - attach_open - 2);
				display_data::avatar_actor_definition::attachment_definition attachment;
				attachment.name = quoted_value(attach_group, "name");
				attachment.node = quoted_value(attach_group, "node");
				if(!attachment.name.empty()) definition.attachments.push_back(std::move(attachment));
				attach_cursor = attach_close;
			}
			if(!definition.name.empty() && !definition.actor_file.empty()
				&& !(keep_existing && state.map_state.map_data.avatar_actor_by_name.contains(definition.name))) {
				auto const index = uint32_t(state.map_state.map_data.avatar_actor_definitions.size());
				state.map_state.map_data.avatar_actor_by_name.insert_or_assign(definition.name, index);
				state.map_state.map_data.avatar_actor_definitions.push_back(std::move(definition));
			}
			cursor = close;
		}
	};
	{
		// The cavalry riders live in avatars_cavalry.gfx and the artillery actors
		// in the sprite pack files. avatars.gfx takes precedence: the sprite packs
		// also redefine some base infantry, which stays on the base models.
		auto interface_dir = simple_fs::open_directory(simple_fs::get_root(state.common_fs), NATIVE("interface"));
		load_avatar_definitions(simple_fs::open_file(interface_dir, NATIVE("avatars.gfx")), false);
		load_avatar_definitions(simple_fs::open_file(interface_dir, NATIVE("avatars_cavalry.gfx")), true);
		for(auto const& other : simple_fs::list_files(interface_dir, NATIVE(".gfx")))
			load_avatar_definitions(simple_fs::open_file(other), true);
	}
	// Rifles and helmets are not listed in the infantry attach blocks. The
	// original executable builds their names from the graphical culture
	// (suffixes "Gun1", "Helmet1", "Helmet2", falling back to "Generic") and
	// hangs them on the hardcoded skeleton nodes "GunNode" and "HelmetNode".
	// It does so only for the Infantry and Cavalry sprites. Deliberate departure:
	// it seems to give only ZuluGC riders a Gun1, but here every rider carries
	// one, which is what the Cavalry_* clips pose the hands for.
	for(auto& definition : state.map_state.map_data.avatar_actor_definitions) {
		auto const& by_name = state.map_state.map_data.avatar_actor_by_name;
		std::string culture;
		std::string helmet_suffix;
		if(definition.name.ends_with("Infantry")) {
			culture = definition.name.substr(0, definition.name.size() - 8);
			helmet_suffix = "Helmet1";
		} else if(definition.name.ends_with("Infantry2")) {
			culture = definition.name.substr(0, definition.name.size() - 9);
			helmet_suffix = "Helmet2";
		} else if(definition.name.ends_with("Cavalry")) {
			culture = definition.name.substr(0, definition.name.size() - 7);
			helmet_suffix = "Helmet1";
		} else {
			continue;
		}
		auto attach_gear = [&](std::string const& suffix, char const* node) {
			for(auto const& name : { culture + suffix, "Generic" + suffix }) {
				if(!by_name.contains(name)) continue;
				definition.attachments.push_back({ name, node });
				return;
			}
		};
		attach_gear("Gun1", "GunNode");
		attach_gear(helmet_suffix, "HelmetNode");
	}
	struct static_mesh_vertex {
		glm::vec3 position_;
		glm::vec2 normal_;
		glm::vec2 texture_coord_;
	};
	struct skinned_mesh_vertex {
		glm::vec3 position_;
		glm::vec2 normal_;
		glm::vec2 texture_coord_;
		glm::uvec4 bone_ids_;
		glm::vec4 bone_weights_;
	};
	std::vector<static_mesh_vertex> static_mesh_vertices;
	std::vector<skinned_mesh_vertex> skinned_infantry_vertices;
	auto asset_root = simple_fs::get_root(state.common_fs);
	auto gfx_anims = simple_fs::open_directory(asset_root, NATIVE("gfx/anims"));
	// Build an independent GPU resource for each original infantry actor. This
	// deliberately shares the already proven vertex layout with the legacy
	// generic actor, but no longer shares its XAC, texture, or animation clips.
	auto is_unit_actor = [](std::string const& name) {
		return name.find("Infantry") != std::string::npos || name.ends_with("Cavalry")
			|| name.ends_with("Artillery") || name.ends_with("Artillery3") || name == "GenericMount";
	};
	auto is_world_actor = [](std::string const& name) {
		if(name.starts_with("building_") || name.starts_with("Generic_house_") || name == "port_blockade" || name == "Flag" || name == "FlagFloating" || name.ends_with("_Canal")) return true;
		for(auto const ship : { "GenericFrigate", "GenericManowar", "GenericTransportship", "GenericSteam_Transport", "GenericRaider",
			"GenericCruiser", "GenericIronclad", "GenericMonitor", "GenericBattleship", "GenericDreadnought" })
			if(name == ship) return true;
		return false;
	};
	auto cache_infantry_actor = [&](display_data::avatar_actor_definition const& definition, bool allow_unanimated = false) {
		// The same GPU vertex representation can carry a rigid attachment actor.
		// Keep ordinary caching infantry-only, but permit explicitly referenced
		// attachments (shadow, spear, equipment) even when they own no XSM clip.
		if(!is_unit_actor(definition.name) && !allow_unanimated) return;
		if(state.map_state.map_data.skinned_infantry_resource_by_actor.contains(definition.name)) return;
		auto basename = [](std::string path) {
			auto const slash = path.find_last_of("\\\\/");
			if(slash != std::string::npos) path.erase(0, slash + 1);
			auto const extension = path.find_last_of('.');
			if(extension != std::string::npos) path.erase(extension);
			return path;
		};
		auto xac_file = simple_fs::open_file(gfx_anims, simple_fs::utf8_to_native(basename(definition.actor_file) + ".xac"));
		if(!xac_file) return;
		emfx::xac_context actor{};
		auto xac_bytes = simple_fs::view_contents(*xac_file);
		parsers::error_handler xac_err(simple_fs::native_to_utf8(simple_fs::get_full_name(*xac_file)));
		emfx::parse_xac(actor, xac_bytes.data, xac_bytes.data + xac_bytes.file_size, xac_err);
		actor.compensate_scale = emfx::detect_scale_compensation(actor);
		if(actor.nodes.empty() || actor.nodes.size() > display_data::max_skinned_infantry_bones) return;
		auto load_motion = [&](std::string const& path, emfx::xsm_context& output) {
			if(path.empty()) return;
			auto f = simple_fs::open_file(gfx_anims, simple_fs::utf8_to_native(basename(path) + ".xsm"));
			if(!f) return;
			auto bytes = simple_fs::view_contents(*f);
			parsers::error_handler motion_err(simple_fs::native_to_utf8(simple_fs::get_full_name(*f)));
			emfx::parse_xsm(output, bytes.data, bytes.data + bytes.file_size, motion_err);
		};
		display_data::skinned_infantry_actor_resource resource;
		resource.actor_name = definition.name;
		resource.actor = actor;
		load_motion(definition.idle_file, resource.idle_motion);
		load_motion(definition.move_file, resource.moving_motion);
		load_motion(definition.attack_file, resource.attack_motion);
		if(resource.idle_motion.submotions.empty() && !allow_unanimated) return;
		resource.scale = definition.scale;
		std::vector<emfx::xac_mat4x4> bind_pose;
		emfx::compose_xsm_global_pose(actor, {}, bind_pose);
		std::map<int32_t, std::vector<display_data::skinned_infantry_vertex>> vertices_by_material;
		bool const is_soldier = definition.name.find("Infantry") != std::string::npos || definition.name.ends_with("Cavalry");
		bool has_skinned_mesh = false;
		for(auto const& node : actor.nodes)
			for(auto const& mesh : node.meshes)
				has_skinned_mesh = has_skinned_mesh || !mesh.influences.empty();
		for(size_t node_i = 0; node_i < actor.nodes.size(); ++node_i) {
			auto const& node = actor.nodes[node_i];
			auto const& node_bind = bind_pose[node_i];
			for(size_t mesh_i = 0; mesh_i < node.meshes.size(); ++mesh_i) {
				if(node.visual_mesh != int32_t(mesh_i)) continue;
				auto const& mesh = node.meshes[mesh_i];
				// Generic_Arab_Infantry and Generic_Euro_Infantry2 still contain the artist's own rifle or
				// headgear, attached to no bone: it would hover in the bind pose while the body moves, and the
				// same items are attached to GunNode and HelmetNode.
				if(is_soldier && has_skinned_mesh && node.parent_id < 0 && mesh.influences.empty()) continue;
				uint32_t offset = 0;
				for(auto const& sub : mesh.submeshes) {
					auto& vertices = vertices_by_material[sub.material_id];
					for(uint32_t i = 0; i + 2 < uint32_t(sub.indices.size()); i += 3) {
						if(mesh.vertices.empty()) continue;
						// No infantry XAC contains a helper ground plane: the only low
						// triangles are boot soles, and authored XAC space is Y-up, so
						// the old `y > -0.1` test rejected every triangle of every actor.
						for(uint32_t corner = 0; corner < 3; ++corner) {
							auto const vi = size_t(sub.indices[i + corner]) + offset;
							auto const& src = mesh.vertices[vi % mesh.vertices.size()];
							auto const& bm = node_bind.m;
							// Skinned vertices are stored in global bind space, so only rigid
							// meshes take their node's transform. Infantry_shadowblob proves
							// it: its mesh node is scaled by 0.3 but is skinned to joint1.
							auto bound = !mesh.influences.empty() ? src : emfx::xac_vector3f{
								bm[0] * src.x + bm[4] * src.y + bm[8] * src.z + bm[12],
								bm[1] * src.x + bm[5] * src.y + bm[9] * src.z + bm[13],
								bm[2] * src.x + bm[6] * src.y + bm[10] * src.z + bm[14] };
							// Hulls and foundations continue below ground level, where the
							// original hides them under water and terrain. The map has no
							// such depth, so flatten that part onto the surface.
							if(is_world_actor(definition.name)) bound.y = std::max(bound.y, 0.f);
							auto const v = emfx::xac_point_to_map_space(bound, definition.scale);
							auto const n = mesh.normals.empty() ? emfx::xac_vector3f{v.x,v.y,v.z} : mesh.normals[vi % mesh.normals.size()];
							auto const uv = mesh.texcoords.empty() ? emfx::xac_vector2f{v.x,v.y} : mesh.texcoords[vi % mesh.texcoords.size()];
							auto const skin = emfx::extract_xac_vertex_skinning(mesh, vi, actor.nodes.size(), uint32_t(node_i));
							vertices.push_back({glm::vec3(v.x,v.y,v.z), glm::vec2(n.x,n.y), glm::vec2(uv.x,uv.y),
								glm::uvec4(skin.bone_ids[0],skin.bone_ids[1],skin.bone_ids[2],skin.bone_ids[3]), glm::vec4(skin.weights.x,skin.weights.y,skin.weights.z,skin.weights.w)});
						}
					}
					offset += sub.num_vertices;
				}
			}
		}
		std::vector<display_data::skinned_infantry_vertex> vertices;
		std::vector<int32_t> range_materials;
		auto is_translucent = [&](int32_t material_id) {
			if(material_id < 0 || size_t(material_id) >= actor.materials.size()) return false;
			auto stem = basename(get_diffuse_layer(actor.materials[size_t(material_id)]).texture);
			for(auto& c : stem) c = char(std::tolower(static_cast<unsigned char>(c)));
			return stem.find("shadow") != std::string::npos || stem.find("smoke") != std::string::npos;
		};
		for(bool const translucent : { false, true }) {
			for(auto const& [material_id, part] : vertices_by_material) {
				if(part.empty() || is_translucent(material_id) != translucent) continue;
				resource.ranges.push_back({ GLint(vertices.size()), GLsizei(part.size()), 0, false, false, translucent });
				range_materials.push_back(material_id);
				vertices.insert(vertices.end(), part.begin(), part.end());
			}
		}
		if(vertices.empty()) return;
		glGenVertexArrays(1, &resource.vao); glGenBuffers(1, &resource.vbo);
		glBindVertexArray(resource.vao); glBindBuffer(GL_ARRAY_BUFFER, resource.vbo);
		glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(sizeof(vertices[0]) * vertices.size()), vertices.data(), GL_STATIC_DRAW);
		glBindVertexBuffer(0, resource.vbo, 0, sizeof(vertices[0]));
		glVertexAttribFormat(0,3,GL_FLOAT,GL_FALSE,offsetof(display_data::skinned_infantry_vertex,position_));
		glVertexAttribFormat(1,2,GL_FLOAT,GL_FALSE,offsetof(display_data::skinned_infantry_vertex,normal_));
		glVertexAttribFormat(2,2,GL_FLOAT,GL_FALSE,offsetof(display_data::skinned_infantry_vertex,texture_coord_));
		glVertexAttribIFormat(3,4,GL_UNSIGNED_INT,offsetof(display_data::skinned_infantry_vertex,bone_ids_));
		glVertexAttribFormat(4,4,GL_FLOAT,GL_FALSE,offsetof(display_data::skinned_infantry_vertex,bone_weights_));
		// Attribute N defaults to buffer binding N; everything here lives in binding 0.
		for(uint32_t attribute = 0; attribute < 5; ++attribute) {
			glEnableVertexAttribArray(attribute);
			glVertexAttribBinding(attribute, 0);
		}
		glBindVertexArray(0);
		// XAC material layers already contain the real Victoria II texture stem
		// (for example `french_infantry_diffuse`).  Appending `Diffuse` here
		// created a non-existent `..._diffuseDiffuse.dds`, silently selecting the
		// generic fallback texture instead.  Probe only existing files and retain
		// the older names as compatibility fallbacks for mod assets.
		auto load_existing_texture = [&](std::string const& name) {
			if(name.empty() || resource.texture) return;
			auto const native_name = simple_fs::utf8_to_native(name);
			if(simple_fs::open_file(gfx_anims, native_name)) {
				resource.texture = load_dds_texture(gfx_anims, native_name);
				if(resource.texture) resource.texture_file = name;
			}
		};
		for(bool const translucent : { false, true }) for(size_t material_index = 0; material_index < actor.materials.size(); ++material_index) {
			if(is_translucent(int32_t(material_index)) != translucent) continue;
			auto const layer = get_diffuse_layer(actor.materials[material_index]);
			if(layer.texture.empty()) continue;
			auto const texture_stem = basename(layer.texture);
			if(layer.texture.ends_with(".dds")) load_existing_texture(basename(layer.texture) + ".dds");
			load_existing_texture(texture_stem + ".dds");
			load_existing_texture(texture_stem + "Diffuse.dds");
			load_existing_texture(texture_stem + "_Diffuse.dds");
		}
		auto const actor_stem = basename(definition.actor_file);
		load_existing_texture(actor_stem + "_diffuse.dds");
		load_existing_texture(actor_stem + "_Diffuse.dds");
		load_existing_texture(actor_stem + "Diffuse.dds");
		load_existing_texture(actor_stem + ".dds");
		// `resource.texture` above is the first authored texture that exists and
		// remains the fallback; give every other material its own.
		for(size_t range = 0; range < resource.ranges.size() && resource.ranges.size() > 1; ++range) {
			auto const material_id = range_materials[range];
			if(material_id < 0 || size_t(material_id) >= actor.materials.size()) continue;
			auto const stem = basename(get_diffuse_layer(actor.materials[size_t(material_id)]).texture);
			if(stem.empty() || stem + ".dds" == resource.texture_file) continue;
			for(auto const suffix : { ".dds", "Diffuse.dds", "_Diffuse.dds" }) {
				auto const native_name = simple_fs::utf8_to_native(stem + suffix);
				if(!simple_fs::open_file(gfx_anims, native_name)) continue;
				resource.ranges[range].texture = load_dds_texture(gfx_anims, native_name);
				break;
			}
		}
		for(size_t range = 0; range < resource.ranges.size(); ++range) {
			// The cloth's material also names its fold normal map (layer type 5).
			if(range_materials[range] >= 0 && size_t(range_materials[range]) < actor.materials.size())
				for(auto const& layer : actor.materials[size_t(range_materials[range])].layers)
					if(uint8_t(layer.map_type) == 5 && !resource.fold_texture)
						resource.fold_texture = load_dds_texture(gfx_anims, simple_fs::utf8_to_native(basename(layer.texture) + ".dds"));
			// `unionjacksquare` is the authored placeholder for the national flag.
			auto const material_id = range_materials[range];
			if(material_id >= 0 && size_t(material_id) < actor.materials.size() && definition.name.find("Artillery") != std::string::npos) {
				// ArtilleryDiffuse, ArtilleryBronzeDiffuse or ArtillerySilverDiffuse
				auto stem = basename(get_diffuse_layer(actor.materials[size_t(material_id)]).texture);
				for(auto& c : stem) c = char(std::tolower(static_cast<unsigned char>(c)));
				resource.ranges[range].is_emblem = stem.starts_with("artillery");
			}
			if(material_id >= 0 && size_t(material_id) < actor.materials.size())
				resource.ranges[range].is_flag = get_diffuse_layer(actor.materials[size_t(material_id)]).texture == "unionjacksquare";
		}
		resource.vertex_count = GLsizei(vertices.size());
		auto const slot = uint32_t(state.map_state.map_data.skinned_infantry_actor_resources.size());
		state.map_state.map_data.skinned_infantry_resource_by_actor.emplace(resource.actor_name, slot);
		if(std::getenv("ALICE_AVATAR_DIAGNOSTICS")) {
			auto const diagnostic_path = std::getenv("ALICE_AVATAR_DIAGNOSTIC_FILE");
			std::ofstream diagnostic(diagnostic_path && *diagnostic_path
				? diagnostic_path : "Alice-Avatar-Diagnostic.log", std::ios::app);
			diagnostic << "actor=" << resource.actor_name
				<< " xac=" << basename(definition.actor_file) + ".xac"
				<< " texture=" << (resource.texture_file.empty() ? "<missing>" : resource.texture_file)
				<< " scale=" << definition.scale
				<< " vertices=" << resource.vertex_count
				<< " materials=" << resource.ranges.size()
				<< " bones=" << resource.actor.nodes.size()
				<< " idle_tracks=" << resource.idle_motion.submotions.size()
				<< " attachments=" << definition.attachments.size();
			for(auto const& attachment : definition.attachments)
				diagnostic << " [" << attachment.name << '@' << attachment.node << ']';
			diagnostic << '\n';
		}
		state.map_state.map_data.skinned_infantry_actor_resources.push_back(std::move(resource));
	};
	for(auto const& definition : state.map_state.map_data.avatar_actor_definitions)
		cache_infantry_actor(definition, is_world_actor(definition.name));
	// A picture lying on the ground.
	auto cache_ground_quad = [&](char const* name, native_string_view folder, native_string_view file, float across) {
		auto mapitems = simple_fs::open_directory(asset_root, folder);
		display_data::skinned_infantry_actor_resource marker;
		marker.actor_name = name;
		marker.texture = load_dds_texture(mapitems, file);
		if(marker.texture) {
			emfx::xac_pp_actor_node node;
			node.name = "Root";
			node.rotation = { 0.f, 0.f, 0.f, 1.f };
			node.scale = { 1.f, 1.f, 1.f };
			marker.actor.nodes.push_back(node);
			std::vector<display_data::skinned_infantry_vertex> quad;
			for(auto const& corner : { glm::vec2(0.f, 0.f), glm::vec2(1.f, 0.f), glm::vec2(1.f, 1.f), glm::vec2(0.f, 0.f), glm::vec2(1.f, 1.f), glm::vec2(0.f, 1.f) })
				quad.push_back({ glm::vec3((corner.x - 0.5f) * across, 0.f, (0.5f - corner.y) * across), glm::vec2(0.f), corner,
					glm::uvec4(0), glm::vec4(1.f, 0.f, 0.f, 0.f) });
			glGenVertexArrays(1, &marker.vao);
			glGenBuffers(1, &marker.vbo);
			glBindVertexArray(marker.vao);
			glBindBuffer(GL_ARRAY_BUFFER, marker.vbo);
			glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(sizeof(quad[0]) * quad.size()), quad.data(), GL_STATIC_DRAW);
			glBindVertexBuffer(0, marker.vbo, 0, sizeof(quad[0]));
			glVertexAttribFormat(0, 3, GL_FLOAT, GL_FALSE, offsetof(display_data::skinned_infantry_vertex, position_));
			glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(display_data::skinned_infantry_vertex, normal_));
			glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(display_data::skinned_infantry_vertex, texture_coord_));
			glVertexAttribIFormat(3, 4, GL_UNSIGNED_INT, offsetof(display_data::skinned_infantry_vertex, bone_ids_));
			glVertexAttribFormat(4, 4, GL_FLOAT, GL_FALSE, offsetof(display_data::skinned_infantry_vertex, bone_weights_));
			for(uint32_t attribute = 0; attribute < 5; ++attribute) {
				glEnableVertexAttribArray(attribute);
				glVertexAttribBinding(attribute, 0);
			}
			glBindVertexArray(0);
			marker.vertex_count = GLsizei(quad.size());
			marker.ranges.push_back({ 0, marker.vertex_count, 0, false, false, true });
			state.map_state.map_data.skinned_infantry_resource_by_actor.emplace(marker.actor_name,
				uint32_t(state.map_state.map_data.skinned_infantry_actor_resources.size()));
			state.map_state.map_data.skinned_infantry_actor_resources.push_back(std::move(marker));
		}
	};
	cache_ground_quad("capital_billboard", NATIVE("gfx/mapitems"), NATIVE("building_capital.dds"), 5.f);
	cache_ground_quad("selection_projection", NATIVE("gfx/test"), NATIVE("selection.dds"), 11.f);
	// Cache every original actor named by an infantry attachment once.  The
	// renderer later uses its parent's animated palette to place these rigid
	// attachment vertices; no disk I/O occurs in the map draw loop.
	for(auto const& definition : state.map_state.map_data.avatar_actor_definitions) {
		if(!is_unit_actor(definition.name)) continue;
		for(auto const& attachment : definition.attachments) {
			auto const found = state.map_state.map_data.avatar_actor_by_name.find(attachment.name);
			if(found != state.map_state.map_data.avatar_actor_by_name.end())
				cache_infantry_actor(state.map_state.map_data.avatar_actor_definitions[found->second], true);
		}
	}
	static const std::array<native_string_view, display_data::max_static_meshes> xac_model_names = {
		NATIVE("capital_bigben"), //0
		NATIVE("capital_eiffeltower"), //1
		NATIVE("Panama_Canel"), //2
		NATIVE("Kiel_Canal"), //3
		NATIVE("Suez_Canal"), //4
		NATIVE("trainstation"), //5 -- railroad present
		NATIVE("Navalbase_Late_Empty"), //6 -- naval base with no ships
		NATIVE("Navalbase_Late_Full"), //7 -- naval base with a docked ship
		NATIVE("Fort_Early"), //8 -- fort
		NATIVE("factory"), //9 -- factory
		NATIVE("Blockade"), //10 -- blockade
		NATIVE("generic_euro_infantry"), //11 -- infantry
		NATIVE("Generic_Frigate"), //12 -- frigate
		NATIVE("Generic_Manowar"), //13 -- manowar
		NATIVE("Generic_Transport_Ship"), //14 -- transport ship
		NATIVE("Horse"), // 15 -- horse
		NATIVE("wake"), // 16 -- ship wake
		NATIVE("Infantry_shadowblob"), // 17 -- shadow blob
		NATIVE("Generic_Euro_Infantry2"), // 18 -- artillery
		NATIVE("buildings_01_1"), // 19 -- housing
		NATIVE("buildings_01_2"), // 20
		NATIVE("buildings_01_3"), // 21
		NATIVE("buildings_02_1"), // 22
		NATIVE("buildings_02_2"), // 23
		NATIVE("buildings_02_3"), // 24
		NATIVE("buildings_03_1"), // 25
		NATIVE("buildings_03_2"), // 26
		NATIVE("buildings_03_3"), // 27
		NATIVE("Fort_Mid2"), //28 -- fort
		NATIVE("Fort_Late"), //29 -- fort
		NATIVE("Navalbase_Early_Empty"), //30 -- naval base with no ships
		NATIVE("Navalbase_Early_Full"), //31 -- naval base with a docked ship
		NATIVE("Navalbase_Mid_Empty"), //32 -- naval base with no ships
		NATIVE("Navalbase_Mid_Full"), //33 -- naval base with a docked ship
		NATIVE("Generic_Battleship"), //34 -- battleship
		NATIVE("Generic_Cruiser"), //35 -- cruiser
		NATIVE("Generic_Ironclad"), //36 -- ironclad
		NATIVE("Generic_Raider"), //37 -- raider
		NATIVE("floating_flag"), //38 -- floating flag
		NATIVE("flag"), //39 -- flag
	};
	static const std::array<float, display_data::max_static_meshes> scaling_factor = {
		1.f, //0
		1.f, //1
		1.f, //2
		1.f, //3
		1.f, //4
		1.f, //5
		1.f, //6
		1.f, //7
		1.f, //8
		0.75f, //9
		1.5f, //10
		1.4f, //11
		2.4f, //12
		0.8f, //13
		1.5f, //14
		1.5f, //15
		1.f, //16
		1.f, //17
		0.7f, //18 -- housing
		0.7f, //19
		0.7f, //20
		0.68f, //21
		0.68f, //22
		0.68f, //23
		0.66f, //24
		0.66f, //25
		0.66f, //26
		1.0f, //27
		1.0f, //28
		1.0f, //29
		1.0f, //30
		1.0f, //31
		1.0f, //32
		1.0f, //33
		1.0f, //34
		1.0f, //35
		1.0f, //36
		1.0f, //37
		1.0f, //38
		1.0f, //39
		1.0f, //40
		1.0f, //41
	};
	constexpr float no_elim = 9999.f + 0.1f;
	constexpr float quad_elim = 9999.f + 0.2f;
	static const std::array<float, display_data::max_static_meshes> elim_factor = {
		-0.1f, //0
		no_elim, //1
		no_elim, //2
		no_elim, //3
		-0.1f, //4
		quad_elim, //5
		-0.1f, //6
		-0.1f, //7
		-0.1f, //8
		quad_elim, //9
		-0.1f, //10
		-0.1f, //11
		-0.1f, //12
		-0.1f, //13
		-0.1f, //14
		no_elim, //15
		-0.1f, //16
		-0.1f, //17
		-0.1f, //18 -- housing
		-0.1f, //19
		-0.1f, //20
		-0.1f, //21
		-0.1f, //22
		-0.1f, //23
		-0.1f, //24
		-0.1f, //25
		-0.1f, //26
		-0.1f, //27
		-0.1f, //28
		-0.1f, //29
		-0.1f, //30
		-0.1f, //31
		-0.1f, //32
		-0.1f, //33
		-0.1f, //34
		-0.1f, //35
		no_elim, //36
		-0.1f, //37
		-0.1f, //38
		-0.1f, //39
		-0.1f, //40
		-0.1f, //41
	};
	state.map_state.map_data.static_mesh_counts.resize(display_data::max_static_meshes);
	state.map_state.map_data.static_mesh_starts.resize(display_data::max_static_meshes);
	for(uint32_t k = 0; k < display_data::max_static_meshes; k++) {
		auto old_size = static_mesh_vertices.size();
		auto f = simple_fs::open_file(gfx_anims, native_string(xac_model_names[k]) + NATIVE(".xac"));
		if(f) {
			parsers::error_handler err(simple_fs::native_to_utf8(simple_fs::get_full_name(*f)));
			auto contents = simple_fs::view_contents(*f);
			emfx::xac_context context{};
			emfx::parse_xac(context, contents.data, contents.data + contents.file_size, err);

			// Infantry is the only current map model with a known compatible XSM
			// idle clip.  Preserve an unbaked actor for this separate skinning path;
			// the existing static importer below still owns every normal map model.
			if(k == 11 && context.nodes.size() <= display_data::max_skinned_infantry_bones) {
				// XAC mesh positions are local to their owning node.  The established
				// static renderer bakes the complete parent-first bind hierarchy before
				// uploading vertices.  The skinned VBO must start from that *same* bind
				// space: an identity palette should be byte-for-byte the static geometry,
				// while the animated palette maps that bind space to the sampled pose.
				// Keep `context` untouched for bone/influence metadata below.
				auto bind_baked_context = context;
				emfx::finish(bind_baked_context);
				// Match Victoria II's original GenericInfantry/FrenchGCInfantry
				// definitions in interface/avatars.gfx.  The game selects idle_3;
				// idle_1 is a different authored variation and was never the
				// canonical standing animation for these actor definitions.
				auto motion_file = simple_fs::open_file(gfx_anims, NATIVE("infantry_idle_3.xsm"));
				if(motion_file) {
					auto motion_contents = simple_fs::view_contents(*motion_file);
					emfx::xsm_context motion{};
					parsers::error_handler motion_err(simple_fs::native_to_utf8(simple_fs::get_full_name(*motion_file)));
					if(emfx::parse_xsm(motion, motion_contents.data, motion_contents.data + motion_contents.file_size, motion_err)) {
						for(size_t node_index = 0; node_index < context.nodes.size(); ++node_index) {
							auto const& node = context.nodes[node_index];
							auto const& bind_baked_node = bind_baked_context.nodes[node_index];
							int32_t mesh_index = 0;
							for(auto const& mesh : node.meshes) {
								if(node.visual_mesh == mesh_index) {
									auto const& bind_baked_mesh = bind_baked_node.meshes[size_t(mesh_index)];
									uint32_t vertex_offset = 0;
									for(auto const& sub : mesh.submeshes) {
										for(uint32_t i = 0; i + 2 < uint32_t(sub.indices.size()); i += 3) {
											if(mesh.vertices.empty() || bind_baked_mesh.vertices.empty()) continue;
											// Match the static importer's infantry-only standing-plane
											// clipping exactly. These authored triangles are harmless in
											// the static path because it drops them, but become enormous
											// visible shards if they reach the skinned stream.
											auto const bind_vertex = [&](uint32_t corner) -> emfx::xac_vector3f const& {
												auto const vertex_index = size_t(sub.indices[i + corner]) + vertex_offset;
												return bind_baked_mesh.vertices[vertex_index % bind_baked_mesh.vertices.size()];
											};
											auto const& v0 = bind_vertex(0);
											auto const& v1 = bind_vertex(1);
											auto const& v2 = bind_vertex(2);
											if(!(v0.y <= elim_factor[k] && v1.y <= elim_factor[k] && v2.y <= elim_factor[k])) continue;
											for(uint32_t j = 0; j < 3; ++j) {
												auto const vertex_index = size_t(sub.indices[i + j]) + vertex_offset;
												auto const& vv = bind_baked_mesh.vertices[vertex_index % bind_baked_mesh.vertices.size()];
												auto const vn = mesh.normals.empty() ? emfx::xac_vector3f{vv.x, vv.y, vv.z} : mesh.normals[vertex_index % mesh.normals.size()];
												auto const vt = mesh.texcoords.empty() ? emfx::xac_vector2f{vv.x, vv.y} : mesh.texcoords[vertex_index % mesh.texcoords.size()];
												auto const skin = emfx::extract_xac_vertex_skinning(mesh, vertex_index, context.nodes.size(), uint32_t(node_index));
												skinned_infantry_vertices.push_back(skinned_mesh_vertex{
													glm::vec3(vv.x, vv.y, vv.z) * scaling_factor[k], glm::vec2(vn.x, vn.y), glm::vec2(vt.x, vt.y),
													glm::uvec4(skin.bone_ids[0], skin.bone_ids[1], skin.bone_ids[2], skin.bone_ids[3]),
													glm::vec4(skin.weights.x, skin.weights.y, skin.weights.z, skin.weights.w)
												});
											}
										}
										vertex_offset += sub.num_vertices;
									}
								}
								++mesh_index;
							}
						}
						if(!skinned_infantry_vertices.empty()) {
							// Keep the source actor intact for the established static
							// fallback import below.  This copy is only made once at map
							// load, never per-frame.
							state.map_state.map_data.skinned_infantry_actor = context;
							state.map_state.map_data.skinned_infantry_idle_motion = std::move(motion);
							auto load_optional_infantry_motion = [&](native_string_view file_name, emfx::xsm_context& destination) {
								auto optional_file = simple_fs::open_file(gfx_anims, file_name);
								if(!optional_file) return;
								auto optional_contents = simple_fs::view_contents(*optional_file);
								emfx::xsm_context optional_motion{};
								parsers::error_handler optional_err(simple_fs::native_to_utf8(simple_fs::get_full_name(*optional_file)));
								if(emfx::parse_xsm(optional_motion, optional_contents.data,
									optional_contents.data + optional_contents.file_size, optional_err)
									&& !optional_motion.submotions.empty()) {
									destination = std::move(optional_motion);
								}
							};
							load_optional_infantry_motion(NATIVE("infantry_moving.xsm"), state.map_state.map_data.skinned_infantry_moving_motion);
							load_optional_infantry_motion(NATIVE("infantry_attack.xsm"), state.map_state.map_data.skinned_infantry_attack_motion);
						}
					}
				}
			}
			// Static meshes retain the historical bind-space baking.  The infantry
			// actor moved above has its own untouched copy for GPU skinning.
			emfx::finish(context);

			auto& texid = state.map_state.map_data.static_mesh_textures[k];
			for(auto const& node : context.nodes) {
				int32_t mesh_index = 0;
				for(auto const& mesh : node.meshes) {
					bool is_collision = node.collision_mesh == mesh_index;
					bool is_visual = node.visual_mesh == mesh_index;

					uint32_t vertex_offset = 0;
					for(auto const& sub : mesh.submeshes) {
						for(uint32_t i = 0; i < uint32_t(sub.indices.size()); i += 3) {
							static_mesh_vertex triangle_vertices[3];
							for(uint32_t j = 0; j < 3; j++) {
								static_mesh_vertex smv;
								auto index = sub.indices[i + j] + vertex_offset;
								auto vv = mesh.vertices[index % mesh.vertices.size()];
								auto vn = mesh.normals.empty()
									? emfx::xac_vector3f{ vv.x, vv.y, vv.z }
								: mesh.normals[index % mesh.normals.size()];
								auto vt = mesh.texcoords.empty()
									? emfx::xac_vector2f{ vv.x, vv.y }
								: mesh.texcoords[index % mesh.texcoords.size()];
								smv.position_ = glm::vec3(vv.x, vv.y, vv.z);
								smv.normal_ = glm::vec3(vn.x, vn.y, vn.z);
								smv.texture_coord_ = glm::vec2(vt.x, vt.y);
								triangle_vertices[j] = smv;
							}
							// Clip standing planes (some models have flat planes
							// beneath them)
							bool keep = is_visual;
							if(elim_factor[k] == no_elim) {
								if(is_visual) {
									for(const auto& smv : triangle_vertices) {
										static_mesh_vertex tmp = smv;
										tmp.position_ *= scaling_factor[k];
										static_mesh_vertices.push_back(tmp);
									}
								}
							} else if(elim_factor[k] == quad_elim) {
								if(triangle_vertices[0].position_.y <= -0.1f
									|| triangle_vertices[1].position_.y <= -0.1f
									|| triangle_vertices[2].position_.y <= -0.1f) {
									for(const auto& smv : triangle_vertices) {
										static_mesh_vertex tmp = smv;
										tmp.position_ *= scaling_factor[k];
										static_mesh_vertices.push_back(tmp);
									}
								}
							} else {
								if(triangle_vertices[0].position_.y <= elim_factor[k]
									&& triangle_vertices[1].position_.y <= elim_factor[k]
									&& triangle_vertices[2].position_.y <= elim_factor[k]) {
									for(const auto& smv : triangle_vertices) {
										static_mesh_vertex tmp = smv;
										tmp.position_ *= scaling_factor[k];
										static_mesh_vertices.push_back(tmp);
									}
								}
							}
						}
						vertex_offset += sub.num_vertices;
						// This is how most models fallback to find their textures...
						if(!texid) {
							auto const& mat = context.materials[sub.material_id];
							auto const& layer = get_diffuse_layer(mat);
							if(layer.texture.empty()) {
								texid = load_dds_texture(gfx_anims, native_string(xac_model_names[k]) + NATIVE("Diffuse.dds"), 0);
								if(!texid) {
									texid = load_dds_texture(gfx_anims, native_string(xac_model_names[k]) + NATIVE("_Diffuse.dds"), 0);
									if(!texid) {
										texid = load_dds_texture(gfx_anims, native_string(xac_model_names[k]) + NATIVE(".dds"), 0);
									}
								}
							} else {
								texid = load_dds_texture(gfx_anims, simple_fs::utf8_to_native(layer.texture + "Diffuse.dds"), 0);
								if(!texid) {
									texid = load_dds_texture(gfx_anims, simple_fs::utf8_to_native(layer.texture + "_Diffuse.dds"), 0);
									if(!texid) {
										texid = load_dds_texture(gfx_anims, simple_fs::utf8_to_native(layer.texture + ".dds"), 0);
									}
								}
							}
						}
					}
					mesh_index++;
				}
			}

			state.map_state.map_data.static_mesh_starts[k] = GLint(old_size);
			state.map_state.map_data.static_mesh_counts[k] = GLsizei(static_mesh_vertices.size() - old_size);
		} else {
			state.map_state.map_data.static_mesh_starts[k] = GLint(old_size);
			state.map_state.map_data.static_mesh_counts[k] = GLsizei(0);
		}
	}

	if(!static_mesh_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, state.map_state.map_data.vbo_array[state.map_state.map_data.vo_static_mesh]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(static_mesh_vertex) * static_mesh_vertices.size(), &static_mesh_vertices[0], GL_STATIC_DRAW);
	}
	if(!skinned_infantry_vertices.empty() && !state.map_state.map_data.skinned_infantry_actor.nodes.empty()) {
		state.map_state.map_data.skinned_infantry_count = GLsizei(skinned_infantry_vertices.size());
		state.map_state.map_data.skinned_infantry_texture = state.map_state.map_data.static_mesh_textures[11];
		glBindBuffer(GL_ARRAY_BUFFER, state.map_state.map_data.vbo_array[state.map_state.map_data.vo_skinned_infantry]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(skinned_mesh_vertex) * skinned_infantry_vertices.size(), skinned_infantry_vertices.data(), GL_STATIC_DRAW);
		glBindVertexArray(state.map_state.map_data.vao_array[state.map_state.map_data.vo_skinned_infantry]);
		glBindVertexBuffer(0, state.map_state.map_data.vbo_array[state.map_state.map_data.vo_skinned_infantry], 0, sizeof(skinned_mesh_vertex));
		glVertexAttribFormat(0, 3, GL_FLOAT, GL_FALSE, offsetof(skinned_mesh_vertex, position_));
		glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(skinned_mesh_vertex, normal_));
		glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(skinned_mesh_vertex, texture_coord_));
		glVertexAttribIFormat(3, 4, GL_UNSIGNED_INT, offsetof(skinned_mesh_vertex, bone_ids_));
		glVertexAttribFormat(4, 4, GL_FLOAT, GL_FALSE, offsetof(skinned_mesh_vertex, bone_weights_));
		for(uint32_t attribute = 0; attribute < 5; ++attribute) {
			glEnableVertexAttribArray(attribute);
			glVertexAttribBinding(attribute, 0);
		}
		glBindVertexArray(0);
	}
	glBindVertexArray(state.map_state.map_data.vao_array[state.map_state.map_data.vo_static_mesh]);
	glBindVertexBuffer(0, state.map_state.map_data.vbo_array[state.map_state.map_data.vo_static_mesh], 0, sizeof(static_mesh_vertex)); // Bind the VBO to 0 of the VAO
	glVertexAttribFormat(0, 3, GL_FLOAT, GL_FALSE, offsetof(static_mesh_vertex, position_)); // Set up vertex attribute format for the position
	glVertexAttribFormat(1, 2, GL_FLOAT, GL_FALSE, offsetof(static_mesh_vertex, normal_)); // Set up vertex attribute format for the normal direction
	glVertexAttribFormat(2, 2, GL_FLOAT, GL_FALSE, offsetof(static_mesh_vertex, texture_coord_)); // Set up vertex attribute format for the texture coordinates
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glVertexAttribBinding(0, 0);
	glVertexAttribBinding(1, 0);
	glVertexAttribBinding(2, 0);
	glBindVertexArray(0);
#endif
}

void display_data::load_map(sys::state& state) {
	auto root = simple_fs::get_root(state.common_fs);
	glGenVertexArrays(vo_count, vao_array);
	glGenBuffers(vo_count, vbo_array);
	load_shaders(root);
	load_static_meshes(state);
	create_meshes();

	auto assets_dir = simple_fs::open_directory(root, NATIVE("assets"));
	auto map_dir = simple_fs::open_directory(root, NATIVE("map"));
	auto map_terrain_dir = simple_fs::open_directory(map_dir, NATIVE("terrain"));
	auto map_items_dir = simple_fs::open_directory(root, NATIVE("gfx/mapitems"));
	auto gfx_anims_dir = simple_fs::open_directory(root, NATIVE("gfx/anims"));

	glGenTextures(1, &textures[texture_diag_border_identifier]);
	if(textures[texture_diag_border_identifier]) {
		glBindTexture(GL_TEXTURE_2D, textures[texture_diag_border_identifier]);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8UI, size_x, size_y);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size_x, size_y, GL_RED_INTEGER, GL_UNSIGNED_BYTE, diagonal_borders.data());
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	ogl::set_gltex_parameters(textures[texture_diag_border_identifier], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);

	textures[texture_terrain] = ogl::make_gl_texture(&terrain_id_map[0], size_x, size_y, 1);
	ogl::set_gltex_parameters(textures[texture_terrain], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);

	textures[texture_provinces] = load_province_map(province_id_map, size_x, size_y);
	// Only mods have a dds version. Preferring the tga would always find the base game's sheet instead.
	auto texturesheet = open_file(map_terrain_dir, NATIVE("texturesheet.dds"));
	if(!texturesheet)
		texturesheet = open_file(map_terrain_dir, NATIVE("texturesheet.tga"));

	texture_arrays[texture_array_terrainsheet] = ogl::load_texture_array_from_file(*texturesheet, 8, 8);

	textures[texture_water_normal] = load_dds_texture(map_terrain_dir, NATIVE("sea_normal.dds"));
	textures[texture_colormap_water] = load_dds_texture(map_terrain_dir, NATIVE("colormap_water.dds"));
	textures[texture_colormap_terrain] = load_dds_texture(map_terrain_dir, NATIVE("colormap.dds"));
	textures[texture_colormap_political] = load_dds_texture(map_terrain_dir, NATIVE("colormap_political.dds"));
	textures[texture_overlay] = load_dds_texture(map_terrain_dir, NATIVE("map_overlay_tile.dds"));
	textures[texture_stripes] = load_dds_texture(map_terrain_dir, NATIVE("stripes.dds"));
	
	textures[texture_river_body] = load_dds_texture(assets_dir, NATIVE("river.dds"));
	ogl::set_gltex_parameters(textures[texture_river_body], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_national_border] = load_dds_texture(assets_dir, NATIVE("nat_border.dds"));
	ogl::set_gltex_parameters(textures[texture_national_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_state_border] = load_dds_texture(assets_dir, NATIVE("state_border.dds"));
	ogl::set_gltex_parameters(textures[texture_state_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_prov_border] = load_dds_texture(assets_dir, NATIVE("prov_border.dds"));
	ogl::set_gltex_parameters(textures[texture_prov_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_imp_border] = load_dds_texture(assets_dir, NATIVE("imp_border.dds"));
	ogl::set_gltex_parameters(textures[texture_imp_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_coastal_border] = load_dds_texture(assets_dir, NATIVE("coastborder.dds"));
	ogl::set_gltex_parameters(textures[texture_coastal_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_railroad] = load_dds_texture(gfx_anims_dir, NATIVE("railroad.dds"));
	ogl::set_gltex_parameters(textures[texture_railroad], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	textures[texture_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("movearrow.tga"));
	ogl::set_gltex_parameters(textures[texture_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_attack_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("attackarrow.tga"));
	ogl::set_gltex_parameters(textures[texture_attack_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_retreat_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("retreatarrow.tga"));
	ogl::set_gltex_parameters(textures[texture_retreat_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_strategy_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("stratarrow.tga"));
	ogl::set_gltex_parameters(textures[texture_strategy_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_objective_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("objectivearrow.tga"));
	ogl::set_gltex_parameters(textures[texture_objective_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_other_objective_unit_arrow] = ogl::make_gl_texture(map_items_dir, NATIVE("otherobjectivearrow.tga"));
	ogl::set_gltex_parameters(textures[texture_other_objective_unit_arrow], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_CLAMP_TO_EDGE);

	textures[texture_hover_border] = load_dds_texture(assets_dir, NATIVE("hover_border.dds"));
	ogl::set_gltex_parameters(textures[texture_imp_border], GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);

	// Get the province_color handle
	// province_color is an array of 2 textures, one for province and the other for stripes
	glGenTextures(1, &texture_arrays[texture_array_province_color]);
	glBindTexture(GL_TEXTURE_2D_ARRAY, texture_arrays[texture_array_province_color]);
	glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, 256, 256, 2);
	ogl::set_gltex_parameters(texture_arrays[texture_array_province_color], GL_TEXTURE_2D_ARRAY, GL_NEAREST, GL_CLAMP_TO_EDGE);

	// Get the province_highlight handle
	glGenTextures(1, &textures[texture_province_highlight]);
	glBindTexture(GL_TEXTURE_2D, textures[texture_province_highlight]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
	ogl::set_gltex_parameters(textures[texture_province_highlight], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);

	// Get the province_fow handle
	glGenTextures(1, &textures[texture_province_fow]);
	glBindTexture(GL_TEXTURE_2D, textures[texture_province_fow]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
	ogl::set_gltex_parameters(textures[texture_province_fow], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);

	// set up sea texture:
	glGenTextures(1, &textures[texture_sea_mask]);
	glBindTexture(GL_TEXTURE_2D, textures[texture_sea_mask]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
	ogl::set_gltex_parameters(textures[texture_sea_mask], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
	province_id_sea_mask.resize(state.world.province_size() + 1);
	for(auto p : state.world.in_province) {
		if(p.id.index() >= state.province_definitions.first_sea_province.index()) {
			province_id_sea_mask[province::to_map_id(p)] = 0xFFFFFFFF;
		} else {
			province_id_sea_mask[province::to_map_id(p)] = 0x00000000;
		}
	}
	gen_prov_color_texture(textures[texture_sea_mask], province_id_sea_mask);


	glBindTexture(GL_TEXTURE_2D, 0);

	uint32_t province_size = state.world.province_size() + 1;
	province_size += 256 - province_size % 256;

	std::vector<uint32_t> test_highlight(province_size);
	gen_prov_color_texture(textures[texture_province_highlight], test_highlight);
	for(uint32_t i = 0; i < test_highlight.size(); ++i) {
		test_highlight[i] = 255;
	}
	std::vector<uint32_t> test_color(province_size * 4);
	for(uint32_t i = 0; i < test_color.size(); ++i) {
		test_color[i] = 255;
	}
	set_province_color(test_color);
}

} // namespace map
