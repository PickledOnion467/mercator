#include <algorithm>
#include <unordered_map>
#include "map_state.hpp"

#include <glm/gtx/intersect.hpp>
#include <glm/gtx/polar_coordinates.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/transform.hpp>

#include "system_state.hpp"
#include "military.hpp"
#include "parsers_declarations.hpp"
#include "gui_graphics.hpp"
#include "gui_element_base.hpp"

#include <set>

namespace map {

dcon::province_id map_state::get_selected_province() {
	return selected_province;
}

// Called to load the map. Will load the texture and shaders from disk
void map_state::load_map(sys::state& state) {
	map_data.load_map(state);
}

map_view map_state::current_view(sys::state& state) {
	// Globe rendering is intentionally disabled; retain only the flat view.
	return map::map_view::flat;
}

void map_state::set_selected_province(dcon::province_id prov_id) {
	unhandled_province_selection = selected_province != prov_id;
	selected_province = prov_id;
}

void map_state::render(sys::state& state, uint32_t screen_x, uint32_t screen_y) {
	update(state);
	glm::vec2 offset = glm::vec2(glm::mod(pos.x, 1.f) - 0.5f, pos.y - 0.5f);
	map_data.render(state, glm::vec2(screen_x, screen_y), offset, zoom,
			current_view(state), active_map_mode, globe_rotation, time_counter);
}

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

void update_unit_arrows(sys::state& state, display_data& map_data) {
	map_data.unit_arrow_vertices.clear();
	map_data.unit_arrow_counts.clear();
	map_data.unit_arrow_starts.clear();

	map_data.attack_unit_arrow_vertices.clear();
	map_data.attack_unit_arrow_counts.clear();
	map_data.attack_unit_arrow_starts.clear();

	map_data.retreat_unit_arrow_vertices.clear();
	map_data.retreat_unit_arrow_counts.clear();
	map_data.retreat_unit_arrow_starts.clear();

	map_data.strategy_unit_arrow_vertices.clear();
	map_data.strategy_unit_arrow_counts.clear();
	map_data.strategy_unit_arrow_starts.clear();

	map_data.objective_unit_arrow_vertices.clear();
	map_data.objective_unit_arrow_counts.clear();
	map_data.objective_unit_arrow_starts.clear();

	map_data.other_objective_unit_arrow_vertices.clear();
	map_data.other_objective_unit_arrow_counts.clear();
	map_data.other_objective_unit_arrow_starts.clear();

	for(auto selected_army : state.selected_armies) {
		if(auto ps = state.world.army_get_path(selected_army); ps.size() > 0) {
			auto dest_controller = state.world.province_get_nation_from_province_control(ps[0]);
			if(state.world.army_get_black_flag(selected_army) || state.world.army_get_is_retreating(selected_army)) {
				auto old_size = map_data.retreat_unit_arrow_vertices.size();
				map_data.retreat_unit_arrow_starts.push_back(GLint(old_size));
				map::make_army_path(state, map_data.retreat_unit_arrow_vertices, selected_army, float(map_data.size_x), float(map_data.size_y));
				map_data.retreat_unit_arrow_counts.push_back(GLsizei(map_data.retreat_unit_arrow_vertices.size() - old_size));
			} else if(state.world.army_get_is_ai_controlled(selected_army)) {
				if(state.local_player_nation && dest_controller && military::are_at_war(state, dest_controller, state.local_player_nation)) {
					auto old_size = map_data.other_objective_unit_arrow_vertices.size();
					map_data.other_objective_unit_arrow_starts.push_back(GLint(old_size));
					map::make_army_path(state, map_data.other_objective_unit_arrow_vertices, selected_army, float(map_data.size_x), float(map_data.size_y));
					map_data.other_objective_unit_arrow_counts.push_back(GLsizei(map_data.other_objective_unit_arrow_vertices.size() - old_size));
				} else {
					auto old_size = map_data.objective_unit_arrow_vertices.size();
					map_data.objective_unit_arrow_starts.push_back(GLint(old_size));
					map::make_army_path(state, map_data.objective_unit_arrow_vertices, selected_army, float(map_data.size_x), float(map_data.size_y));
					map_data.objective_unit_arrow_counts.push_back(GLsizei(map_data.objective_unit_arrow_vertices.size() - old_size));
				}
			} else if(state.local_player_nation && dest_controller && military::are_at_war(state, dest_controller, state.local_player_nation)) {
				auto old_size = map_data.attack_unit_arrow_vertices.size();
				map_data.attack_unit_arrow_starts.push_back(GLint(old_size));
				map::make_army_path(state, map_data.attack_unit_arrow_vertices, selected_army, float(map_data.size_x), float(map_data.size_y));
				map_data.attack_unit_arrow_counts.push_back(GLsizei(map_data.attack_unit_arrow_vertices.size() - old_size));
			} else {
				auto old_size = map_data.unit_arrow_vertices.size();
				map_data.unit_arrow_starts.push_back(GLint(old_size));
				map::make_army_path(state, map_data.unit_arrow_vertices, selected_army, float(map_data.size_x), float(map_data.size_y));
				map_data.unit_arrow_counts.push_back(GLsizei(map_data.unit_arrow_vertices.size() - old_size));
			}
		}
	}
	for(auto selected_navy : state.selected_navies) {
		if(state.world.navy_get_is_retreating(selected_navy)) {
			auto old_size = map_data.retreat_unit_arrow_vertices.size();
			map_data.retreat_unit_arrow_starts.push_back(GLint(old_size));
			map::make_navy_path(state, map_data.retreat_unit_arrow_vertices, selected_navy, float(map_data.size_x), float(map_data.size_y));
			map_data.retreat_unit_arrow_counts.push_back(GLsizei(map_data.retreat_unit_arrow_vertices.size() - old_size));
		} else {
			auto old_size = map_data.unit_arrow_vertices.size();
			map_data.unit_arrow_starts.push_back(GLint(old_size));
			map::make_navy_path(state, map_data.unit_arrow_vertices, selected_navy, float(map_data.size_x), float(map_data.size_y));
			map_data.unit_arrow_counts.push_back(GLsizei(map_data.unit_arrow_vertices.size() - old_size));
		}
	}

	if(!map_data.unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.unit_arrow_vertices.size(), map_data.unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	if(!map_data.attack_unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_attack_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.attack_unit_arrow_vertices.size(), map_data.attack_unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	if(!map_data.retreat_unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_retreat_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.retreat_unit_arrow_vertices.size(), map_data.retreat_unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	if(!map_data.strategy_unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_strategy_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.strategy_unit_arrow_vertices.size(), map_data.strategy_unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	if(!map_data.objective_unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_objective_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.objective_unit_arrow_vertices.size(), map_data.objective_unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	if(!map_data.other_objective_unit_arrow_vertices.empty()) {
		glBindBuffer(GL_ARRAY_BUFFER, map_data.vbo_array[map_data.vo_other_objective_unit_arrow]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(curved_line_vertex) * map_data.other_objective_unit_arrow_vertices.size(), map_data.other_objective_unit_arrow_vertices.data(), GL_STATIC_DRAW);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void update_bbox(std::array<glm::vec2, 5>& bbox, glm::vec2 p) {
	if(p.x <= bbox[1].x) {
		bbox[1] = p;
	} if(p.y <= bbox[2].y) {
		bbox[2] = p;
	} if(p.x >= bbox[3].x) {
		bbox[3] = p;
	} if(p.y >= bbox[4].y) {
		bbox[4] = p;
	}
}

bool is_inside_bbox(std::array<glm::vec2, 5>& bbox, glm::vec2 p) {
	if(p.x <= bbox[1].x) {
		return false;
	} if(p.y <= bbox[2].y) {
		return false;
	} if(p.x >= bbox[3].x) {
		return false;
	} if(p.y >= bbox[4].y) {
		return false;
	}

	return true;
}

void update_bbox_negative(std::array<glm::vec2, 5>& bbox, glm::vec2 p) {
	if(!is_inside_bbox(bbox, p))
		return;

	//auto mp = p.get_mid_point();
	//if(mp.x <= bbox[0].x)
	//	bbox[1].x = mp.x * 0.1f + bbox[1].x * 0.9f;
	//if(mp.x >= bbox[0].x)
	//	bbox[3].x = mp.x * 0.1f + bbox[3].x * 0.9f;
}

dcon::nation_id get_top_overlord(sys::state& state, dcon::nation_id n) {
	auto olr = state.world.nation_get_overlord_as_subject(n);
	auto ol = state.world.overlord_get_ruler(olr);
	auto ol_temp = n;

	while(ol && state.world.nation_get_owned_province_count(ol) > 0) {
		olr = state.world.nation_get_overlord_as_subject(ol);
		ol_temp = ol;
		ol = state.world.overlord_get_ruler(olr);
	}

	return ol_temp;
}

// Country labels, rebuilt to follow the original map. One label is laid along
// each contiguous landmass a country owns: a gently curved line through the middle
// of its long axis, capitals spread out to fill about seventy percent of it.
// The constants were fitted to the original map text of 1836 Europe.
void update_text_lines(sys::state& state, display_data& map_data) {
	constexpr int32_t step = 3; // map pixels between samples
	constexpr float min_area = 150.f;
	constexpr float fill = 0.70f;
	constexpr float cap_per_run = 0.098f;
	constexpr float cap_per_thickness = 0.36f;
	constexpr float min_cap = 4.5f;
	constexpr float max_cap = 30.f;

	auto const size_x = int32_t(map_data.size_x);
	auto const size_y = int32_t(map_data.size_y);
	auto const sea_start = state.province_definitions.first_sea_province.index();
	if(size_x <= 0 || size_y <= 0 || map_data.province_id_map.size() < size_t(size_x) * size_t(size_y))
		return;

	// Group provinces: neighbours over land with the same owner.
	std::vector<int32_t> group_of(state.world.province_size(), -1);
	std::vector<std::vector<dcon::province_id>> groups;
	for(int32_t i = 0; i < sea_start; ++i) {
		auto const start = dcon::province_id(dcon::province_id::value_base_t(i));
		auto const owner = state.world.province_get_nation_from_province_ownership(start);
		if(!owner || group_of[size_t(i)] >= 0)
			continue;
		auto const g = int32_t(groups.size());
		groups.emplace_back();
		groups.back().push_back(start);
		group_of[size_t(i)] = g;
		for(size_t next = 0; next < groups.back().size(); ++next) {
			auto const current = groups.back()[next];
			for(auto adj : state.world.province_get_province_adjacency(current)) {
				if((adj.get_type() & province::border::non_adjacent_bit) != 0)
					continue;
				auto const other = adj.get_connected_provinces(adj.get_connected_provinces(0).id != current ? 0 : 1).id;
				if(!other || other.index() >= sea_start || group_of[size_t(other.index())] >= 0)
					continue;
				if(state.world.province_get_nation_from_province_ownership(other) != owner)
					continue;
				group_of[size_t(other.index())] = g;
				groups.back().push_back(other);
			}
		}
	}

	std::vector<std::vector<glm::vec2>> samples(groups.size());
	for(int32_t y = 0; y < size_y; y += step) {
		for(int32_t x = 0; x < size_x; x += step) {
			auto const p = province::from_map_id(map_data.province_id_map[size_t(y) * size_t(size_x) + size_t(x)]);
			if(!p || p.index() >= sea_start)
				continue;
			auto const g = group_of[size_t(p.index())];
			if(g >= 0)
				samples[size_t(g)].emplace_back(float(x), float(y));
		}
	}
	// Only the group holding the capital, another continent, or a comparably large
	// landmass carries a label: the original does not repeat names on every exclave.
	std::vector<size_t> capital_samples(state.world.nation_size(), 0);
	for(size_t g = 0; g < groups.size(); ++g) {
		auto const owner = state.world.province_get_nation_from_province_ownership(groups[g][0]);
		auto const capital = state.world.nation_get_capital(owner);
		if(capital && capital.id.index() < sea_start && group_of[size_t(capital.id.index())] == int32_t(g))
			capital_samples[size_t(owner.index())] = samples[g].size();
	}

	std::vector<country_label> labels;
	for(size_t g = 0; g < groups.size(); ++g) {
		auto const& group = groups[g];
		auto& points = samples[g];
		if(float(points.size()) * float(step * step) < min_area)
			continue;
		auto p = dcon::fatten(state.world, group[0]);
		auto n = p.get_nation_from_province_ownership();
		if(!n || n.get_owned_province_count() == 0)
			continue;
		if(auto const capital = n.get_capital(); capital && group_of[size_t(capital.id.index())] != int32_t(g)) {
			if(capital.get_continent() == p.get_continent()
				&& float(points.size()) < 0.6f * float(capital_samples[size_t(n.id.index())]))
				continue;
		}

		auto nation_name = text::produce_simple_string(state, text::get_name(state, n));
		auto prefix_remove = text::produce_simple_string(state, "map_remove_prefix");
		if(nation_name.starts_with(prefix_remove)) {
			nation_name.erase(0, prefix_remove.size());
		}
		auto acronym_expand = text::produce_simple_string(state, "map_expand_acronym");
		if(acronym_expand.size() > 0 && nation_name.starts_with(acronym_expand)) {
			nation_name.erase(0, acronym_expand.size());
			auto acronym_expand_to = text::produce_simple_string(state, "map_expand_acronym_to");
			nation_name.insert(0, acronym_expand_to.data(), acronym_expand_to.size());
		}

		std::string name = nation_name;
		bool connected_to_capital = false;
		for(auto member : group) {
			if(n.get_capital().id == member)
				connected_to_capital = true;
		}
		text::substitution_map sub{};
		text::add_to_substitution_map(sub, text::variable_type::adj, text::get_adjective(state, n));
		text::add_to_substitution_map(sub, text::variable_type::country, std::string_view(nation_name));
		text::add_to_substitution_map(sub, text::variable_type::province, p);
		text::add_to_substitution_map(sub, text::variable_type::state, p.get_state_membership());
		text::add_to_substitution_map(sub, text::variable_type::continentname, p.get_continent().get_name());
		if(!connected_to_capital) {
			// Adjective + " " + Continent
			name = text::resolve_string_substitution(state, "map_label_adj_continent", sub);
			// 66% of the provinces correspond to a single national identity
			// then it gets named after that identity
			ankerl::unordered_dense::map<int32_t, uint32_t> map;
			uint32_t total_provinces = 0;
			dcon::province_id last_province;
			bool in_same_state = true;
			for(auto member : group) {
				auto candidate = dcon::fatten(state.world, member);
				if(candidate.get_state_membership() != p.get_state_membership())
					in_same_state = false;
				++total_provinces;
				for(const auto core : candidate.get_core_as_province()) {
					uint32_t v = 1;
					if(auto const it = map.find(core.get_identity().id.index()); it != map.end()) {
						v += it->second;
					}
					map.insert_or_assign(core.get_identity().id.index(), v);
				}
			}
			if(in_same_state == true) {
				name = text::resolve_string_substitution(state, "map_label_adj_state", sub);
			}
			if(total_provinces <= 2) {
				// Adjective + Province name
				name = text::resolve_string_substitution(state, "map_label_adj_province", sub);
			} else {
				for(const auto& e : map) {
					if(float(e.second) / float(total_provinces) >= 0.75f) {
						// Adjective + " " + National identity
						auto const nid = dcon::national_identity_id(dcon::national_identity_id::value_base_t(e.first));
						if(auto k = state.world.national_identity_get_name(nid); state.key_is_localized(k)) {
							if(nid == n.get_primary_culture().get_group_from_culture_group_membership().get_identity_from_cultural_union_of()
							|| nid == n.get_identity_from_identity_holder()) {
								if(n.get_capital().get_continent() == p.get_continent()) {
									//cultural union tag -> use our name
									name = text::produce_simple_string(state, text::get_name(state, n));
									//Get cardinality
									auto p1 = n.get_capital().get_mid_point();
									auto p2 = p.get_mid_point();
									auto radians = glm::atan(p1.y - p2.y, p2.x - p1.x);
									auto degrees = std::fmod(glm::degrees(radians) + 45.f, 360.f);
									if(degrees < 0.f) {
										degrees = 360.f + degrees;
									}
									assert(degrees >= 0.f && degrees <= 360.f);
									//fallback just in the very unlikely case
									name = text::resolve_string_substitution(state, "map_label_adj_state", sub);
									if(degrees >= 0.f && degrees < 90.f) {
										name = text::resolve_string_substitution(state, "map_label_east_country", sub);
									} else if(degrees >= 90.f && degrees < 180.f) {
										name = text::resolve_string_substitution(state, "map_label_south_country", sub);
									} else if(degrees >= 180.f && degrees < 270.f) {
										name = text::resolve_string_substitution(state, "map_label_west_country", sub);
									} else if(degrees >= 270.f && degrees < 360.f) {
										name = text::resolve_string_substitution(state, "map_label_north_country", sub);
									}
									break;
								}
							} else {
								text::add_to_substitution_map(sub, text::variable_type::tag, state.world.national_identity_get_name(nid));
								name = text::resolve_string_substitution(state, "map_label_adj_tag", sub);
							}
						}
					}
				}
			}
		}
		if(name.empty())
			continue;

		// A landmass across the map edge is measured in one piece.
		bool touches_left = false;
		bool touches_right = false;
		for(auto const& point : points) {
			touches_left = touches_left || point.x < float(step);
			touches_right = touches_right || point.x >= float(size_x - 2 * step);
		}
		if(touches_left && touches_right)
			for(auto& point : points)
				if(point.x < float(size_x) * 0.5f)
					point.x += float(size_x);

		glm::vec2 center(0.f);
		for(auto const& point : points)
			center += point;
		center /= float(points.size());
		float xx = 0.f;
		float yy = 0.f;
		float xy = 0.f;
		for(auto const& point : points) {
			auto const d = point - center;
			xx += d.x * d.x;
			yy += d.y * d.y;
			xy += d.x * d.y;
		}
		if(xx + yy <= 0.f)
			continue;
		// Round countries such as France read upwards in the original, so the
		// vertical is favoured in proportion to how little long axis there is.
		float const elongation = std::sqrt((xx - yy) * (xx - yy) + 4.f * xy * xy) / (xx + yy);
		float const bias = 1.f + 0.22f * std::pow(std::max(0.f, 1.f - elongation), 1.5f);
		float angle = 0.5f * std::atan2(2.f * xy * bias, xx - yy * bias * bias);
		float const steepest = glm::radians(88.f);
		if(angle <= -steepest)
			angle += glm::pi<float>();
		glm::vec2 const axis(std::cos(angle), std::sin(angle));
		glm::vec2 const across(-axis.y, axis.x);

		float uu = 0.f;
		float vv = 0.f;
		for(auto const& point : points) {
			auto const d = point - center;
			uu += glm::dot(d, axis) * glm::dot(d, axis);
			vv += glm::dot(d, across) * glm::dot(d, across);
		}
		float const spread = std::sqrt(uu / float(points.size()));
		float const width = std::sqrt(vv / float(points.size()));
		if(spread < 1.f)
			continue;

		// Curve through the middle of the land, stiff against bending.
		float const column = float(step) * 1.5f;
		std::unordered_map<int32_t, glm::vec2> columns; // sum of v, count
		for(auto const& point : points) {
			auto const d = point - center;
			auto& entry = columns[int32_t(std::lround(glm::dot(d, axis) / column))];
			entry += glm::vec2(glm::dot(d, across), 1.f);
		}
		glm::dmat3 normal(0.0);
		glm::dvec3 rhs(0.0);
		for(auto const& [index, entry] : columns) {
			double const x = double(index) * column / spread;
			if(std::abs(x) > 1.9)
				continue;
			glm::dvec3 const basis(1.0, x, x * x);
			for(int r = 0; r < 3; ++r) {
				rhs[r] += basis[r] * entry.x;
				for(int c = 0; c < 3; ++c)
					normal[c][r] += basis[r] * basis[c] * entry.y;
			}
		}
		normal[2][2] += 0.35 * double(points.size());
		if(std::abs(glm::determinant(normal)) < 1e-9)
			continue;
		glm::vec3 curve(glm::inverse(normal) * rhs);
		curve.z = std::clamp(curve.z, -0.5f * width, 0.5f * width);
		auto curve_at = [&](float u) {
			float const x = u / spread;
			return curve.x + curve.y * x + curve.z * x * x;
		};
		auto inside = [&](float u, float v) {
			auto const at = center + axis * u + across * v;
			auto const px = (int32_t(std::lround(at.x)) % size_x + size_x) % size_x;
			auto const py = int32_t(std::lround(at.y));
			if(py < 0 || py >= size_y)
				return false;
			auto const prov = province::from_map_id(map_data.province_id_map[size_t(py) * size_t(size_x) + size_t(px)]);
			return prov && prov.index() < sea_start && group_of[size_t(prov.index())] == int32_t(g);
		};
		// Longest stretch of the curve over the country, jumping small gaps.
		float best_start = 0.f;
		float best_end = -1.f;
		float run_start = 0.f;
		float run_end = 0.f;
		bool in_run = false;
		float gap = 0.f;
		float const longest_gap = std::max(4.f, 0.12f * spread);
		for(float u = -3.f * spread; u <= 3.f * spread; u += 1.f) {
			if(inside(u, curve_at(u))) {
				if(!in_run) {
					run_start = u;
					in_run = true;
				}
				run_end = u;
				gap = 0.f;
			} else if(in_run) {
				gap += 1.f;
				if(gap > longest_gap)
					in_run = false;
			}
			if(in_run && run_end - run_start > best_end - best_start) {
				best_start = run_start;
				best_end = run_end;
			}
		}
		float const run = best_end - best_start;
		if(run <= 0.f)
			continue;
		float const middle = (best_start + best_end) * 0.5f;
		std::vector<float> thickness;
		for(int32_t sample = -6; sample <= 6; ++sample) {
			float const u = middle + float(sample) / 12.f * run * 0.7f;
			float const v = curve_at(u);
			float up = 0.f;
			float down = 0.f;
			while(up < 400.f && inside(u, v + up))
				up += 1.f;
			while(down < 400.f && inside(u, v - down))
				down += 1.f;
			thickness.push_back(up + down);
		}
		std::sort(thickness.begin(), thickness.end());

		country_label label;
		label.name = std::move(name);
		label.center = center;
		label.axis = axis;
		label.spread = spread;
		label.curve = curve;
		label.middle = middle;
		label.length = fill * run;
		label.max_cap = std::min({ max_cap, cap_per_run * run, cap_per_thickness * thickness[3] });
		label.min_cap = min_cap;
		labels.push_back(std::move(label));
	}
	map_data.set_country_labels(state, labels);

	if(state.cheat_data.province_names) {
		std::vector<text_line_generator_data> p_text_data;
		for(auto p : state.world.in_province) {
			if(p.get_name()) {
				std::string name = text::produce_simple_string(state, p.get_name());
				p_text_data.emplace_back(text::stored_glyphs(state, text::font_selection::map_font, name), glm::vec4(0.f, 0.f, 0.f, 0.f), p.get_mid_point() - glm::vec2(5.f, 0.f), glm::vec2(10.f, 10.f));
			}
		}
		map_data.set_province_text_lines(state, p_text_data);
	}
}

void map_state::update(sys::state& state) {
	std::chrono::time_point<std::chrono::steady_clock> now = std::chrono::steady_clock::now();
	// Set the last_update_time if it hasn't been set yet
	if(last_update_time == std::chrono::time_point<std::chrono::steady_clock>{})
		last_update_time = now;

	update_unit_arrows(state, map_data);

	// Update railroads, only if railroads are being built and we have 'em enabled
	if(state.user_settings.railroads_enabled && state.railroad_built.load(std::memory_order::acquire)) {
		state.map_state.map_data.update_railroad_paths(state);
		state.railroad_built.store(false, std::memory_order::release);
	}

	auto microseconds_since_last_update = std::chrono::duration_cast<std::chrono::microseconds>(now - last_update_time);
	float seconds_since_last_update = (float)(microseconds_since_last_update.count() / 1e6);
	last_update_time = now;

	time_counter += seconds_since_last_update;
	time_counter = (float)std::fmod(time_counter, 600.f); // Reset it after every 10 minutes

	if((left_arrow_key_down xor right_arrow_key_down) or (up_arrow_key_down xor down_arrow_key_down)) {
		glm::vec2 arrow_key_velocity_vector{};
		if (left_arrow_key_down) {
			arrow_key_velocity_vector.x -= 1.f;
		}
		if (right_arrow_key_down) {
			arrow_key_velocity_vector.x += 1.f;
		}
		if (up_arrow_key_down) {
			arrow_key_velocity_vector.y -= 1.f;
		}
		if (down_arrow_key_down) {
			arrow_key_velocity_vector.y += 1.f;
		}
		arrow_key_velocity_vector = glm::normalize(arrow_key_velocity_vector);
		arrow_key_velocity_vector *= 0.175f;
		if(shift_key_down)
			arrow_key_velocity_vector *= glm::e<float>();
		pos_velocity += arrow_key_velocity_vector;
	}

	if(state.user_settings.mouse_edge_scrolling) {
		glm::vec2 mouse_pos_percent{ state.mouse_x_position / float(state.x_size), state.mouse_y_position / float(state.y_size) };
		glm::vec2 cursor_velocity_vector{ 0.0f, 0.0f };

		//check if mouse is at edge of screen, in order to move the map
		if(mouse_pos_percent.x < 0.02f) {
			cursor_velocity_vector.x -= 1.f;
		} else if(mouse_pos_percent.x > 0.98f) {
			cursor_velocity_vector.x += 1.f;
		}
		if(mouse_pos_percent.y < 0.02f) {
			cursor_velocity_vector.y -= 1.f;
		} else if(mouse_pos_percent.y > 0.98f) {
			cursor_velocity_vector.y += 1.f;
		}
	
		// check if the vector length is not zero before normalizing
		if(glm::length(cursor_velocity_vector) != 0.0f) {
			cursor_velocity_vector = glm::normalize(cursor_velocity_vector);
			cursor_velocity_vector *= 0.175f;
			pos_velocity += cursor_velocity_vector;
		}
	}

	pos_velocity /= 1.125;

	glm::vec2 velocity = pos_velocity * (seconds_since_last_update / zoom);
	velocity.x *= float(map_data.size_y) / float(map_data.size_x);
	pos += velocity;

	pos.x = glm::mod(pos.x, 1.f);
	pos.y = glm::clamp(pos.y, 0.f, 1.f);

	glm::vec2 mouse_pos{ state.mouse_x_position, state.mouse_y_position };
	glm::vec2 screen_size{ state.x_size, state.y_size };
	glm::vec2 screen_center = screen_size / 2.f;
	auto view_mode = current_view(state);
	glm::vec2 pos_before_zoom;
	bool valid_pos = screen_to_map(mouse_pos, screen_size, view_mode, pos_before_zoom);

	auto zoom_diff = (zoom_change * seconds_since_last_update) / (1 / zoom);
	zoom += zoom_diff;
	zoom_change *= std::exp(-seconds_since_last_update * state.user_settings.zoom_speed);
	zoom = glm::clamp(zoom, min_zoom, max_zoom);

	glm::vec2 pos_after_zoom;
	if(valid_pos && screen_to_map(mouse_pos, screen_size, view_mode, pos_after_zoom)) {
		switch(state.user_settings.zoom_mode) {
		case sys::map_zoom_mode::panning:
			pos += pos_before_zoom - pos_after_zoom;
			break;
		case sys::map_zoom_mode::inverted:
			pos -= pos_before_zoom - pos_after_zoom;
			break;
		case sys::map_zoom_mode::to_cursor:
			if(zoom_change < 0.f) {
				pos -= pos_before_zoom - pos_after_zoom;
			} else {
				pos += pos_before_zoom - pos_after_zoom;
			}
			break;
		case sys::map_zoom_mode::away_from_cursor:
			if(zoom_change < 0.f) {
				pos += pos_before_zoom - pos_after_zoom;
			} else {
				pos -= pos_before_zoom - pos_after_zoom;
			}
			break;
		case sys::map_zoom_mode::centered:
			//no pos change
			break;
		default:
			break;
		}
	}

	static float keyboard_zoom_change = 0.f;
	if(pgup_key_down) {
		keyboard_zoom_change += 0.1f;
	}
	if(pgdn_key_down) {
		keyboard_zoom_change -= 0.1f;
	}

	glm::vec2 pos_before_keyboard_zoom;
	valid_pos = screen_to_map(screen_center, screen_size, view_mode, pos_before_keyboard_zoom);

	auto keyboard_zoom_diff = (keyboard_zoom_change * seconds_since_last_update) / (1 / zoom);
	zoom += keyboard_zoom_diff;
	keyboard_zoom_change *= std::exp(-seconds_since_last_update * state.user_settings.zoom_speed);
	zoom = glm::clamp(zoom, min_zoom, max_zoom);

	glm::vec2 pos_after_keyboard_zoom;
	if(valid_pos && screen_to_map(screen_center, screen_size, view_mode, pos_after_keyboard_zoom)) {
		pos += pos_before_keyboard_zoom - pos_after_keyboard_zoom;
	}


	globe_rotation = glm::rotate(glm::mat4(1.f), (0.25f - pos.x) * 2 * glm::pi<float>(), glm::vec3(0, 0, 1));
	// Rotation axis
	glm::vec3 axis = glm::vec3(globe_rotation * glm::vec4(1, 0, 0, 0));
	axis.z = 0;
	axis = glm::normalize(axis);
	axis.y *= -1;
	globe_rotation = glm::rotate(globe_rotation, (-pos.y + 0.5f) * glm::pi<float>(), axis);


	if(unhandled_province_selection) {
		map_mode::update_map_mode(state);
		map_data.set_selected_province(state, selected_province);
		unhandled_province_selection = false;
	}
}

void map_state::set_province_color(std::vector<uint32_t> const& prov_color, map_mode::mode new_map_mode) {
	active_map_mode = new_map_mode;
	map_data.set_province_color(prov_color);
}

void map_state::set_terrain_map_mode() {
	active_map_mode = map_mode::mode::terrain;
}

void map_state::on_key_down(sys::virtual_key keycode, sys::key_modifiers mod) {
	switch (keycode) {
	case sys::virtual_key::LEFT:
		left_arrow_key_down = true;
		break;
	case sys::virtual_key::RIGHT:
		right_arrow_key_down = true;
		break;
	case sys::virtual_key::UP:
		up_arrow_key_down = true;
		break;
	case sys::virtual_key::DOWN:
		down_arrow_key_down = true;
		break;
	case sys::virtual_key::PRIOR:
		pgup_key_down = true;
		break;
	case sys::virtual_key::NEXT:
		pgdn_key_down = true;
		break;
	case sys::virtual_key::SHIFT:
		shift_key_down = true;
		break;
	default:
		break;
	}
}

void map_state::on_key_up(sys::virtual_key keycode, sys::key_modifiers mod) {
	switch(keycode) {
	case sys::virtual_key::LEFT:
		left_arrow_key_down = false;
		break;
	case sys::virtual_key::RIGHT:
		right_arrow_key_down = false;
		break;
	case sys::virtual_key::UP:
		up_arrow_key_down = false;
		break;
	case sys::virtual_key::DOWN:
		down_arrow_key_down = false;
		break;
	case sys::virtual_key::PRIOR:
		pgup_key_down = false;
		break;
	case sys::virtual_key::NEXT:
		pgdn_key_down = false;
		break;
	case sys::virtual_key::SHIFT:
		shift_key_down = false;
		break;
	default:
		break;
	}
}

void map_state::set_pos(glm::vec2 new_pos) {
	pos.x = glm::mod(new_pos.x, 1.f);
	pos.y = glm::clamp(new_pos.y, 0.f, 1.0f);
}

void map_state::center_map_on_province(sys::state& state, dcon::province_id p) {
	if(!p)
		return;

	auto map_pos = state.world.province_get_mid_point(p);
	map_pos.x /= float(map_data.size_x);
	map_pos.y /= float(map_data.size_y);
	map_pos.y = 1.0f - map_pos.y;
	set_pos(map_pos);
}

void map_state::on_mouse_wheel(int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y, sys::key_modifiers mod,
		float amount) {
	constexpr auto zoom_speed_factor = 15.f;

	zoom_change = (amount / 5.f) * zoom_speed_factor;
}

void map_state::on_mouse_move(int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y, sys::key_modifiers mod) {
	auto mouse_pos = glm::vec2(x, y);
	auto screen_size = glm::vec2(screen_size_x, screen_size_y);
	if(is_dragging) { // Drag the map with middlemouse
		glm::vec2 map_pos;
		screen_to_map(mouse_pos, screen_size, map_view::flat, map_pos);

		set_pos(pos + last_camera_drag_pos - glm::vec2(map_pos));
	}
	glm::vec2 mouse_diff = glm::abs(last_unit_box_drag_pos - mouse_pos);
	if((mouse_diff.x > std::ceil(screen_size_x * 0.0025f) || mouse_diff.y > std::ceil(screen_size_y * 0.0025f))
		&& left_mouse_down)
	{
		auto pos1 = last_unit_box_drag_pos / screen_size;
		auto pos2 = mouse_pos / screen_size;
		auto pixel_size = glm::vec2(1) / screen_size;
		map_data.set_drag_box(true, pos1, pos2, pixel_size);
	} else {
		map_data.set_drag_box(false, {}, {}, {});
	}	
}

bool map_state::screen_to_map(glm::vec2 screen_pos, glm::vec2 screen_size, map_view view_mode, glm::vec2& map_pos) {
	if(view_mode == map_view::globe) {
		screen_pos -= screen_size * 0.5f;
		screen_pos /= screen_size;
		screen_pos.x *= screen_size.x / screen_size.y;

		float cursor_radius = glm::length(screen_pos);
		glm::vec3 cursor_pos = glm::vec3(screen_pos.x, -10 * zoom, -screen_pos.y);
		glm::vec3 cursor_direction = glm::vec3(0, 1, 0);
		glm::vec3 sphere_center = glm::vec3(0, 0, 0);
		float sphere_radius = zoom / glm::pi<float>();

		glm::vec3 intersection_pos;
		glm::vec3 intersection_normal;

		if(glm::intersectRaySphere(cursor_pos, cursor_direction, sphere_center, sphere_radius, intersection_pos,
			intersection_normal)) {
			intersection_pos = glm::mat3(glm::inverse(globe_rotation)) * intersection_pos;
			float theta = std::acos(std::clamp(intersection_pos.z / glm::length(intersection_pos), -1.f, 1.f));
			float phi = std::atan2(intersection_pos.y, intersection_pos.x);
			float pi = glm::pi<float>();
			map_pos = glm::vec2((phi / (2 * pi)) + 0.5f, theta / pi);
			return true;
		}
		return false;
	} else if (view_mode == map_view::globe_perspect) {
		float aspect_ratio = screen_size.x / screen_size.y;
		float pi = glm::pi<float>();

		//normalize screen
		screen_pos -= screen_size * 0.5f;
		screen_pos /= -screen_size;

		//perspective values
		float near_plane = 0.1f;
		float far_plane = 1.2f;
		float right = near_plane * tan(pi / 6.f) / zoom * aspect_ratio * 2.f;
		float top = near_plane * tan(pi / 6.f) / zoom * 2.f;

		//transform screen plane to near plane
		screen_pos.x *= right;
		screen_pos.y *= top;

		//set up data for glm::intersectRaySphere
		float cursor_radius = glm::length(screen_pos);
		glm::vec3 camera = glm::vec3(0.f, 0.f, 0.f);
		glm::vec3 cursor_pos = glm::vec3(screen_pos.x, screen_pos.y, -near_plane);
		glm::vec3 cursor_direction = glm::normalize(cursor_pos);
		glm::vec3 sphere_center = glm::vec3(0.f, 0.f, -1.2f);
		float sphere_radius = 1.f / pi;


		glm::vec3 intersection_pos;
		glm::vec3 intersection_normal;

		if(glm::intersectRaySphere(camera, cursor_direction, sphere_center, sphere_radius, intersection_pos,
			intersection_normal)) {
			intersection_pos -= sphere_center;

			intersection_pos = glm::vec3(-intersection_pos.x, -intersection_pos.z, intersection_pos.y);

			intersection_pos = glm::mat3(glm::inverse(globe_rotation)) * intersection_pos;
			float theta = std::acos(std::clamp(intersection_pos.z / glm::length(intersection_pos), -1.f, 1.f));
			float phi = std::atan2(intersection_pos.y, intersection_pos.x);
			map_pos = glm::vec2((phi / (2.f * pi)) + 0.5f, theta / pi);
			return true;
		}
		return false;
	} else {
		screen_pos -= screen_size * 0.5f;
		screen_pos /= screen_size;
		screen_pos.x *= screen_size.x / screen_size.y;
		screen_pos.x *= float(map_data.size_y) / float(map_data.size_x);

		screen_pos /= zoom;
		screen_pos += pos;
		map_pos = screen_pos;
		return (map_pos.x >= 0 && map_pos.y >= 0 && map_pos.x <= map_data.size_x && map_pos.y <= map_data.size_y);
	}
}

void map_state::on_mbuttom_down(int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y, sys::key_modifiers mod) {
	auto mouse_pos = glm::vec2(x, y);
	auto screen_size = glm::vec2(screen_size_x, screen_size_y);

	glm::vec2 map_pos;
	screen_to_map(mouse_pos, screen_size, map_view::flat, map_pos);

	last_camera_drag_pos = map_pos;
	is_dragging = true;
	pos_velocity = glm::vec2(0);
}

void map_state::on_mbuttom_up(int32_t x, int32_t y, sys::key_modifiers mod) {
	is_dragging = false;
}

void map_state::on_lbutton_down(sys::state& state, int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y,
		sys::key_modifiers mod) {
	left_mouse_down = true;
	map_data.set_drag_box(false, {}, {}, {});
	last_unit_box_drag_pos = glm::vec2(x, y);
}

void map_state::on_lbutton_up(sys::state& state, int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y,
		sys::key_modifiers mod) {
	left_mouse_down = false;
	map_data.set_drag_box(false, {}, {}, {});
	auto mouse_pos = glm::vec2(x, y);
	glm::vec2 mouse_diff = glm::abs(last_unit_box_drag_pos - mouse_pos);
	if(mouse_diff.x <= std::ceil(screen_size_x * 0.0025f) && mouse_diff.y <= std::ceil(screen_size_y * 0.0025f)) {
		auto screen_size = glm::vec2(screen_size_x, screen_size_y);
		glm::vec2 map_pos;
		if(!screen_to_map(mouse_pos, screen_size, current_view(state), map_pos)) {
			return;
		}
		map_pos *= glm::vec2(float(map_data.size_x), float(map_data.size_y));
		auto idx = int32_t(map_data.size_y - map_pos.y) * int32_t(map_data.size_x) + int32_t(map_pos.x);
		if(0 <= idx && size_t(idx) < map_data.province_id_map.size()) {
			// Mouse-down already plays the canonical Victoria 2 map click.  Do not
			// layer the legacy Alice province-select effect on mouse release.
			auto fat_id = dcon::fatten(state.world, province::from_map_id(map_data.province_id_map[idx]));
			if(map_data.province_id_map[idx] < province::to_map_id(state.province_definitions.first_sea_province)) {
				set_selected_province(province::from_map_id(map_data.province_id_map[idx]));
				//state.current_scene.
			} else {
				set_selected_province(dcon::province_id{});
			}
		} else {
			set_selected_province(dcon::province_id{});
		}
	}
}


void map_state::on_rbutton_down(sys::state& state, int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y,
		sys::key_modifiers mod) {
	auto mouse_pos = glm::vec2(x, y);
	auto screen_size = glm::vec2(screen_size_x, screen_size_y);
	glm::vec2 map_pos;
	if(!screen_to_map(mouse_pos, screen_size, current_view(state), map_pos)) {
		return;
	}
	map_pos *= glm::vec2(float(map_data.size_x), float(map_data.size_y));
	auto idx = int32_t(map_data.size_y - map_pos.y) * int32_t(map_data.size_x) + int32_t(map_pos.x);
	if(0 <= idx && size_t(idx) < map_data.province_id_map.size()) {

	} else {
		set_selected_province(dcon::province_id{});
	}
}

dcon::province_id map_state::get_province_under_mouse(sys::state& state, int32_t x, int32_t y, int32_t screen_size_x, int32_t screen_size_y) {
	auto mouse_pos = glm::vec2(x, y);
	auto screen_size = glm::vec2(screen_size_x, screen_size_y);
	glm::vec2 map_pos;
	if(!map_state::screen_to_map(mouse_pos, screen_size, current_view(state), map_pos)) {
		return dcon::province_id{};
	}
	map_pos *= glm::vec2(float(map_data.size_x), float(map_data.size_y));
	auto idx = int32_t(map_data.size_y - map_pos.y) * int32_t(map_data.size_x) + int32_t(map_pos.x);
	if(0 <= idx && size_t(idx) < map_data.province_id_map.size()) {
		auto fat_id = dcon::fatten(state.world, province::from_map_id(map_data.province_id_map[idx]));
		//if(map_data.province_id_map[idx] < province::to_map_id(state.province_definitions.first_sea_province)) {
		return province::from_map_id(map_data.province_id_map[idx]);
		/*} else {
			return dcon::province_id{};
		}*/
	} else {
		return dcon::province_id{};
	}
}

bool map_state::map_to_screen(sys::state& state, glm::vec2 map_pos, glm::vec2 screen_size, glm::vec2& screen_pos) {
	switch(state.user_settings.map_is_globe) {
	case sys::projection_mode::globe_ortho:
		{
			glm::vec3 cartesian_coords;
			float section = 200;
			float pi = glm::pi<float>();
			float angle_x1 = 2 * pi * std::floor(map_pos.x * section) / section;
			float angle_x2 = 2 * pi * std::floor(map_pos.x * section + 1) / section;
			if(!std::isfinite(angle_x1)) {
				assert(false);
				angle_x1 = 0.0f;
			}
			if(!std::isfinite(angle_x2)) {
				assert(false);
				angle_x2 = 0.0f;
			}
			if(!std::isfinite(map_pos.x)) {
				assert(false);
				map_pos.x = 0.0f;
			}
			if(!std::isfinite(map_pos.y)) {
				assert(false);
				map_pos.y = 0.0f;
			}
			cartesian_coords.x = std::lerp(std::cos(angle_x1), std::cos(angle_x2), std::fmod(map_pos.x * section, 1.f));
			cartesian_coords.y = std::lerp(std::sin(angle_x1), std::sin(angle_x2), std::fmod(map_pos.x * section, 1.f));

			float angle_y = (1.f - map_pos.y) * pi;
			cartesian_coords.x *= std::sin(angle_y);
			cartesian_coords.y *= std::sin(angle_y);
			cartesian_coords.z = std::cos(angle_y);
			cartesian_coords = glm::mat3(globe_rotation) * cartesian_coords;
			cartesian_coords /= glm::pi<float>();
			cartesian_coords.x *= -1;
			cartesian_coords.y *= -1;
			if(cartesian_coords.y > 0) {
				return false;
			}
			cartesian_coords += glm::vec3(0.5f);

			screen_pos = glm::vec2(cartesian_coords.x, cartesian_coords.z);
			screen_pos = (2.f * screen_pos - glm::vec2(1.f));
			screen_pos *= zoom;
			screen_pos.x *= screen_size.y / screen_size.x;
			screen_pos = ((screen_pos + glm::vec2(1.f)) * 0.5f);
			screen_pos *= screen_size;
			return true;
		}
	case sys::projection_mode::globe_perpect:
		{
			float aspect_ratio = screen_size.x / screen_size.y;

			glm::vec3 cartesian_coords;
			float section = 200;
			float angle_x1 = 2.f * glm::pi<float>() * std::floor(map_pos.x * section) / section;
			float angle_x2 = 2.f * glm::pi<float>() * std::floor(map_pos.x * section + 1) / section;
			if(!std::isfinite(angle_x1)) {
				assert(false);
				angle_x1 = 0.0f;
			}
			if(!std::isfinite(angle_x2)) {
				assert(false);
				angle_x2 = 0.0f;
			}
			if(!std::isfinite(map_pos.x)) {
				assert(false);
				map_pos.x = 0.0f;
			}
			if(!std::isfinite(map_pos.y)) {
				assert(false);
				map_pos.y = 0.0f;
			}
			cartesian_coords.x = std::lerp(std::cos(angle_x1), std::cos(angle_x2), std::fmod(map_pos.x * section, 1.f));
			cartesian_coords.y = std::lerp(std::sin(angle_x1), std::sin(angle_x2), std::fmod(map_pos.x * section, 1.f));

			float angle_y = (map_pos.y) * glm::pi<float>();
			cartesian_coords.x *= std::sin(angle_y);
			cartesian_coords.y *= std::sin(angle_y);
			cartesian_coords.z = std::cos(angle_y);

			glm::vec3 temp_vector = cartesian_coords;

			// Apply rotation
			cartesian_coords.z *= -1;
			cartesian_coords = glm::mat3(globe_rotation) * cartesian_coords;
			cartesian_coords.z *= -1;

			cartesian_coords /= glm::pi<float>(); // Will make the zoom be the same for the globe and flat map
			cartesian_coords.x *= -1;
			cartesian_coords.z *= -1;

			float temp = cartesian_coords.z;
			cartesian_coords.z = cartesian_coords.y;
			cartesian_coords.y = temp;

			// shift the globe away from camera
			cartesian_coords.z -= 1.2f;
			float near_plane = 0.1f;

			// optimal far plane for culling out invisible part of a planet
			constexpr float tangent_length_square = 1.2f * 1.2f - 1 / glm::pi<float>() / glm::pi<float>();
			float far_plane = tangent_length_square / 1.2f;

			float right = near_plane * tan(glm::pi<float>() / 6.f) / zoom;
			float top = near_plane * tan(glm::pi<float>() / 6.f) / zoom;

			cartesian_coords.x *= near_plane / right;
			cartesian_coords.y *= near_plane / top;

			// depth calculations just for reference
			float w = -cartesian_coords.z;
			cartesian_coords.z = -(far_plane + near_plane) / (far_plane - near_plane) * cartesian_coords.z - 2 * far_plane * near_plane / (far_plane - near_plane);

			if(cartesian_coords.z > far_plane) {
				return false;
			}

			screen_pos = glm::vec2(cartesian_coords.x, cartesian_coords.y) / w;
			//screen_pos = (2.f * screen_pos - glm::vec2(1.f));
			//screen_pos *= zoom;
			screen_pos.x *= screen_size.y / screen_size.x;
			screen_pos = ((screen_pos + glm::vec2(1.f)) * 0.5f);
			screen_pos *= screen_size;
			return true;
		}
	case sys::projection_mode::flat:
		{
			map_pos -= pos;

			if(map_pos.x >= 0.5f)
				map_pos.x -= 1.0f;
			if(map_pos.x < -0.5f)
				map_pos.x += 1.0f;

			map_pos *= zoom;

			map_pos.x *= float(map_data.size_x) / float(map_data.size_y);
			map_pos.x *= screen_size.y / screen_size.x;
			map_pos *= screen_size;
			map_pos += screen_size * 0.5f;
			screen_pos = map_pos;
			if(screen_pos.x >= float(std::numeric_limits<int16_t>::max() / 2))
				return false;
			if(screen_pos.x <= float(std::numeric_limits<int16_t>::min() / 2))
				return false;
			if(screen_pos.y >= float(std::numeric_limits<int16_t>::max() / 2))
				return false;
			if(screen_pos.y <= float(std::numeric_limits<int16_t>::min() / 2))
				return false;
			return true;
		}
	case sys::projection_mode::num_of_modes:
		return false;
	default:
		return false;
	}
}

glm::vec2 map_state::normalize_map_coord(glm::vec2 p) {
	auto new_pos = p / glm::vec2{ float(map_data.size_x), float(map_data.size_y) };
	new_pos.y = 1.f - new_pos.y;
	return new_pos;
}

} // namespace map
