#include <sstream>
#include <algorithm>
#include <array>
#include <random>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <bit>
#include <cassert>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>
#ifdef _MSC_VER
#pragma warning(push)
// The inherited parser headers shadow locals. Keep the preview itself at /W4.
#pragma warning(disable: 4456)
#endif
#include "simple_fs.hpp"
#include "constants.hpp"
#include "unordered_dense.h"
#include "dcon_generated.hpp"
#include "container_types.hpp"
#include "parsers_declarations.hpp"
#include "cyto_any.hpp"
#include "date_interface.hpp"
#include "system_state.hpp"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include "game_module.hpp"
#include "serialization.hpp"
#include "opengl_wrapper.hpp"
#include "texture.hpp"
#include "Windowsx.h"
#include <psapi.h>

namespace extension {
namespace {
constexpr uint32_t rgb(unsigned r, unsigned g, unsigned b) {
	return r | (g << 8) | (b << 16) | 0xff000000u;
}
constexpr auto ocean = rgb(44, 83, 113);
constexpr auto background = rgb(27, 34, 42);
} // namespace
} // namespace extension
#include "world_preview_seasons.hpp"
#include "world_preview_vegetation.hpp"
#include "world_preview_catalog.hpp"
#include "world_preview_clock.hpp"
#include "world_preview_snapshot.hpp"
#include "world_preview_campaign.hpp"
#include "world_preview_sampler.hpp"
#include <map>
#include "world_preview_visibility.hpp"
#include "world_preview_controls_win.hpp"
#include "eu4_preview_military_sim.hpp"
#include "eu4_music.hpp"
#include "eu4_preview_graphics_settings.hpp"
#include "world_preview_ui_win.hpp"
#include "world_preview_labels_win.hpp"
#include "world_preview_font_tests.hpp"
#include "world_preview_label_paths.hpp"
#include "world_preview_label_paths_tests.hpp"
#include "eu4_preview_pdx.hpp"
#include "eu4_preview_rig.hpp"
#include "world_preview_camera.hpp"
#include "world_preview_relief.hpp"
#include "world_preview_border_style.hpp"
#include "world_preview_lighting.hpp"
#include "world_preview_contour_raster.hpp"
#include "world_preview_boundaries.hpp"
#include "world_preview_trade_routes.hpp"
#include "world_preview_move_arrows.hpp"
#include "world_preview_trade_boats.hpp"
#include "world_preview_contours_glsl.hpp"
#include "world_preview_terrain_glsl.hpp"
#include "world_preview_season_glsl.hpp"
#include "world_preview_map_glsl.hpp"
#include "world_preview_refraction.hpp"
#include "world_preview_scene_restore.hpp"
#include "world_preview_surface_probe.hpp"
#include "world_preview_mesh_win.hpp"
#include "world_preview_texture_tests.hpp"
#include "world_preview_terrain_tests.hpp"
#include "world_preview_lighting_tests.hpp"
#ifdef MERCATOR_EU4_PREVIEW
#include "eu4_preview_import.hpp"
#include <glm/gtc/quaternion.hpp>
#include "world_preview_parity_capture.hpp"
#include "world_preview_water_capture.hpp"
#endif
#include "world_preview_terrain_assets.hpp"
#include "eu4_preview_rulers.hpp"
#include "eu4_preview_institutions.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_spending.hpp"
#include "eu4_preview_ai_buildings.hpp"
#include "eu4_preview_ai_institutions.hpp"
#include "eu4_preview_ai_alliances.hpp"
#include "eu4_preview_ai_annex.hpp"
#include "eu4_preview_ai_favors.hpp"
#include "eu4_preview_ai_claims.hpp"
#include "eu4_preview_colonies.hpp"
#include "eu4_preview_ai_attitude.hpp"
#include "eu4_preview_save_state.hpp"
namespace extension {
namespace {
constexpr auto start = sys::year_month_day{1444, 11, 11};
constexpr auto end = sys::year_month_day{1445, 1, 1};
struct preview_data {
	std::vector<uint32_t> colors{background};
	std::vector<std::wstring> info{L"No province selected"};
	std::vector<uint8_t> save;
	preview_catalog catalog;
	bool synthetic = true;
};

bool load_fixture(sys::state& state, void* context) {
	auto& data = *static_cast<preview_data*>(context);
	auto& raster = state.map_state.map_data;
	raster.size_x = 129;
	raster.size_y = 61;
	const auto red = state.world.create_nation();
	const auto green = state.world.create_nation();
	state.world.nation_set_color(red, rgb(211, 83, 69));
	state.world.nation_set_color(green, rgb(68, 178, 127));
	data.catalog.countries.resize(3);
	for(const auto nation : {red, green}) {
		state.world.nation_set_diplomatic_points(nation, 3.f);
		auto& entry = data.catalog.countries[nation == red ? 1 : 2];
		entry.nation = nation;
		entry.color = state.world.nation_get_color(nation);
	}
	for(unsigned i = 0; i < 6; ++i) {
		const auto p = state.world.create_province();
		const auto owner = i % 2 == 0 ? red : green;
		if(i != 5) state.world.force_create_province_ownership(p, owner);
		data.colors.push_back(i == 5 ? ocean : state.world.nation_get_color(owner));
		const auto owner_index = i == 5 ? 0u : 1u + i % 2;
		data.catalog.owners.push_back(owner_index);
		data.catalog.controllers.push_back(owner_index);
		data.catalog.paintable_land.push_back(i != 5);
		if(owner_index) ++data.catalog.countries[owner_index].owned;
		data.info.push_back(L"Synthetic province " + std::to_wstring(i + 1) +
			(i == 5 ? L" | water" : i % 2 == 0 ? L" | Ember" : L" | Cedar"));
	}
	state.province_definitions.first_sea_province = province::from_map_id(6);
	raster.province_id_map.resize(size_t(raster.size_x) * raster.size_y);
	for(unsigned y = 0; y < raster.size_y; ++y)
		for(unsigned x = 0; x < raster.size_x; ++x)
			raster.province_id_map[size_t(y) * raster.size_x + x] =
				uint16_t(1 + x * 3 / raster.size_x + (y * 2 / raster.size_y) * 3);
	return true;
}

struct water_style {
	glm::vec3 color{44.f / 255.f, 83.f / 255.f, 113.f / 255.f};
	std::optional<float> shade, reflection_mip_limit;
};
water_style preview_water_style() {
	water_style style;
	const auto setting = [](char const* key) {
		char* raw = nullptr;
		size_t size = 0;
		const auto result = _dupenv_s(&raw, &size, key);
		std::unique_ptr<char, decltype(&std::free)> text(raw, std::free);
		return result == 0 && text ? std::string(text.get(), size - 1) : std::string{};
	};
	const auto tint = setting("MERCATOR_WATER_COLOR");
	if(tint.size() == 7 && tint.front() == '#') {
		uint32_t color = 0;
		const auto [last, ec] = std::from_chars(tint.data() + 1, tint.data() + tint.size(), color, 16);
		if(ec == std::errc{} && last == tint.data() + tint.size())
			style.color = glm::vec3((color >> 16) & 255u, (color >> 8) & 255u, color & 255u) / 255.f;
	}
	const auto bounded = [&](char const* key, float maximum) -> std::optional<float> {
		const auto text = setting(key);
		float value = 0.f;
		const auto [last, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
		if(ec == std::errc{} && last == text.data() + text.size() && value >= 0.f && value <= maximum) return value;
		return {};
	};
	style.shade = bounded("MERCATOR_WATER_SHADE", 1.f);
	style.reflection_mip_limit = bounded("MERCATOR_WATER_REFLECTION_MAX_LOD", 10.f);
	return style;
}

constexpr char marker_vertex[] = R"GLSL(
layout(location=0) in vec3 point;
out float emphasized;
out vec2 marker_uv;
uniform vec2 pixel_size;
uniform float diameter;
void main() {
	vec2 corner = vec2(gl_VertexID % 2, gl_VertexID / 2);
	float size = point.z < 2.0 ? diameter + 4.0 * point.z : diameter - 1.0;
	gl_Position = vec4(point.xy + (corner - 0.5) * size * pixel_size, 0.0, 1.0);
	marker_uv = corner;
	emphasized = point.z;
}
)GLSL";
constexpr char marker_fragment[] = R"GLSL(
in float emphasized;
in vec2 marker_uv;
out vec4 frag_color;
void main() {
	vec2 delta = abs(marker_uv - vec2(0.5));
	float edge = length(delta);
	if(emphasized == 3.0) edge = delta.x + delta.y;
	if(emphasized == 4.0) edge = max(delta.x, delta.y);
	float coverage = 1.0 - smoothstep(.40, .50, edge);
	if(coverage <= 0.0) discard;
	vec3 fill = mix(vec3(0.96, 0.94, 0.84), vec3(1.0, 0.74, 0.26), min(emphasized, 1.0));
	if(emphasized == 2.0) fill = vec3(0.83, 0.82, 0.70);
	if(emphasized == 3.0) fill = vec3(0.20, 0.82, 0.96);
	if(emphasized == 4.0) fill = vec3(0.96, 0.46, 0.24);
	vec3 outline = vec3(.12, .14, .16);
	frag_color = vec4(mix(fill, outline, smoothstep(.30, .41, edge)), coverage);
}
)GLSL";



// The seed of one of the run's dice: its own switch, else MERCATOR_SEED mixed with the dice's number, else 1444.
// MERCATOR_UI_TRACE: each mouse press and release (where, whether the interface claims it, the control hit) and each
// interface command run, on stderr, for replaying and checking input.
static bool preview_ui_trace() {
	static const bool on = GetEnvironmentVariableA("MERCATOR_UI_TRACE", nullptr, 0) > 0;
	return on;
}
static unsigned preview_dice_seed(char const* name, unsigned which) {
	char v[32] = {};
	if(GetEnvironmentVariableA(name, v, sizeof(v))) return unsigned(std::strtoul(v, nullptr, 10));
	if(GetEnvironmentVariableA("MERCATOR_SEED", v, sizeof(v))) return unsigned(std::strtoul(v, nullptr, 10)) * 2u + which;
	return 1444u;
}
struct preview {
	sys::state& state;
	preview_data& data;
	HWND hwnd = nullptr, panel = nullptr;
	preview_controls controls;
	preview_world_interface frontend;
	std::wstring ui_date;
	GLuint marker_program = 0, marker_vao = 0, marker_vbo = 0;
	std::vector<glm::vec3> marker_points;
	unsigned country = 0;
	bool markers = false, fullscreen = false, terrain = false, captions = false;
	bool captions_loaded = false, sites = false;
	preview_labels labels;
	std::vector<uint8_t> dirty_label_countries;
	preview_relief relief;
	preview_boundaries boundaries;
	preview_trade_routes trade_routes;
	preview_move_arrows move_arrows;
	// The dynasty map mode's names: bordering countries whose rulers share a dynasty are named once, by the dynasty, across
	// all their land (the owner's observation of EU4). label_group maps each country to its group's largest member.
	std::vector<unsigned> label_group;
	bool dynasty_labels = false;
	void refresh_label_groups() {
		auto const& cat = data.catalog;
		const size_t n = cat.countries.size();
		label_group.resize(n);
		for(size_t i = 0; i < n; ++i) label_group[i] = unsigned(i);
		if(!dynasty_labels) { labels.rename_countries(cat, {}); return; }
		const auto find = [&](unsigned c) { while(label_group[c] != c) c = label_group[c] = label_group[label_group[c]]; return c; };
		const auto dynasty = [&](unsigned c) -> std::wstring const& { return cat.countries[c].ruler_dynasty; };
		for(size_t p = 1; p < cat.owners.size() && p < cat.neighbors.size(); ++p) {
			const unsigned a = cat.owners[p];
			if(!a || a >= n || dynasty(a).empty()) continue;
			for(const auto q : cat.neighbors[p]) {
				const unsigned b = q < cat.owners.size() ? cat.owners[q] : 0u;
				if(!b || b == a || b >= n || dynasty(b) != dynasty(a)) continue;
				const unsigned ra = find(a), rb = find(b);
				if(ra == rb) continue;
				// The larger country leads the group (its label anchors).
				if(cat.countries[ra].owned >= cat.countries[rb].owned) label_group[rb] = ra; else label_group[ra] = rb;
			}
		}
		std::vector<std::wstring> names(n);
		for(size_t i = 1; i < n; ++i) {
			label_group[i] = find(unsigned(i));
			if(!dynasty(unsigned(i)).empty()) names[i] = dynasty(unsigned(i));
		}
		labels.rename_countries(cat, names);
	}
	std::unordered_map<int, float> arrow_growth; // army -> the arrow's grown length this frame (map units)
	// army -> its progress at the last change and the day's gain then: the arrow's filled part glides through each day by the
	// clock's share of the day (Mercator's smoothing; EU4's vProgress_MoveArmy.y is not traced between days).
	std::unordered_map<int, std::pair<float, float>> arrow_progress;
	std::optional<std::chrono::steady_clock::time_point> arrow_clock;
	bool instant_arrows = false; // captures draw the arrow at full length
	// FUN_141447cf0: a unit's model stands at its province's position; when the unit enters the next province the model walks
	// there at NGraphics.LAND_UNIT_MOVEMENT_SPEED / NAVAL_UNIT_MOVEMENT_SPEED map units a second (12) (+0x30 grows by
	// speed x time, clamped at the path point of the unit's current province). The day-by-day progress toward the next
	// province is shown by the arrow's fill, not by the model.
	std::vector<glm::vec2> army_model_at;  // map uv where each army's model stands now; x < 0 before it is placed
	std::vector<uint16_t> army_model_province;
	std::optional<std::chrono::steady_clock::time_point> walk_clock;
	glm::vec2 army_visual_at(preview_army const& army) const {
		const size_t i = size_t(&army - data.catalog.armies.data());
		if(i < army_model_at.size() && army_model_at[i].x >= 0.f) return army_model_at[i];
		return preview_army_anchor(data.catalog, army, army.location);
	}
	void advance_army_walk() {
		auto const& cat = data.catalog;
		const auto now = std::chrono::steady_clock::now();
		const float dt = walk_clock ? std::min(.25f, std::chrono::duration<float>(now - *walk_clock).count()) : 0.f;
		walk_clock = now;
		const auto size = map_size_texels();
		const float land = float(cat.defines.get("NGraphics.LAND_UNIT_MOVEMENT_SPEED", 12.0));
		const float naval = float(cat.defines.get("NGraphics.NAVAL_UNIT_MOVEMENT_SPEED", 12.0));
		if(army_model_at.size() != cat.armies.size()) {
			army_model_at.assign(cat.armies.size(), glm::vec2(-1.f));
			army_model_province.assign(cat.armies.size(), 0xffff);
		}
		for(size_t i = 0; i < cat.armies.size(); ++i) {
			auto const& army = cat.armies[i];
			const auto goal = preview_army_anchor(cat, army, army.location);
			auto& at = army_model_at[i];
			// A new unit, a jump of more than one province (teleport, a loaded save) or a capture: placed at once.
			const bool adjacent = army_model_province[i] < cat.neighbors.size() &&
				std::ranges::find(cat.neighbors[army_model_province[i]], army.location) != cat.neighbors[army_model_province[i]].end();
			if(at.x < 0.f || goal.x < 0.f || instant_arrows || (army_model_province[i] != army.location && !adjacent)) {
				at = goal;
				army_model_province[i] = army.location;
				continue;
			}
			army_model_province[i] = army.location;
			glm::vec2 d = goal - at;
			d.x = glm::mod(d.x + .5f, 1.f) - .5f;
			const float length = glm::length(d * size), step = dt * (army.navy ? naval : land);
			at = length <= step || length < 1e-4f ? goal : glm::vec2(glm::mod(at.x + d.x * step / length, 1.f), at.y + d.y * step / length);
		}
	}
	preview_trade_boats trade_boats;
	float trade_boats_clock = -1.f;      // wave_time at their last step
	struct { unsigned boats = 0; bool buildings = false, routes = false; } trade_boat_probe; // the last frame's, for the tests
	std::array<GLuint, 4> ground_textures{};
	GLint terrain_max_mip = 0;
	bool raised_terrain = true, light_terrain = true, detail_terrain = true, terrain_source_lod = false;
	preview_camera_profile camera_settings;
	std::optional<preview_camera> reference_camera;
	preview_lighting lighting;
	bool perspective_view = false;
	preview_meshes models;
	bool show_models = true, country_panel = false, show_vegetation = true, show_ground_objects = true;
	float terrain_mix = 0.f;
	bool outlines = true, overview_sea_borders = false, clip_map_edges = true;
	bool smooth_contours = true, refine_border_junctions = true;
	bool fragment_shore_strokes = true, vector_shore_strokes = true, align_shore_strokes = true;
	bool use_height_coast = false; // see the shore inset: EU4's coast follows the province map
	float shore_inset = .32f, shore_inset_width = .13f; // land colour fades in this far inside the coast (texels)
	float height_coast_level = 93.8f, height_coast_offset = .55f, height_coast_spread = 1.f; // EU4's water plane in height codes; line offset in texels
	water_style water;
	std::array<GLuint, 2> map_layers{};
	std::array<GLuint, 4> seasonal_palettes{};
	GLuint winter_field = 0, snow_noise = 0, drawn_terrain_palette = 0;
	bool show_seasons = true, show_snow = true, show_season_light = true;
	GLuint wave_normal = 0, wave_noise = 0, reflection = 0, tree_tint = 0, tree_season = 0, underwater_tile = 0;
	GLint reflection_last_mip = 0;
	bool seamless_water_reflections = false;
	std::optional<float> bound_reflection_mip_limit;
	float close_reflection_mip_limit(float zoom) const {
		const float authored_last = float(reflection_last_mip);
		const float detail = glm::smoothstep(8.f, 26.f, zoom);
		return glm::mix(authored_last, std::min(authored_last, water.reflection_mip_limit.value_or(authored_last)), detail);
	}
	bool use_tree_tint = true, use_tree_geography = true, finest_foliage = false;
	float wave_time = 0.f, water_clock_rate = 1.f;
	// Country and province name opacities. The interactive loop eases them toward the camera's targets; a capture,
	// which never advances visuals, draws the targets directly.
	float country_name_fade = 1.f, province_name_fade = 0.f, country_name_target = 1.f, province_name_target = 0.f;
	// The fog of war's strength (vFoWOpacity_Time.x): EU4's province-name fade, stepped even while names are hidden.
	float fog_fade = 1.f, fog_target = 1.f;
	bool ease_name_fades = false;
	float zoom_target = 0.f;
	std::optional<glm::vec2> zoom_anchor;
	glm::vec2 zoom_cursor{};
	bool show_rivers = true, animate_water = true, use_water_refraction = false;
	bool use_river_material = false;
	preview_water_refraction refraction;
	preview_scene_restore scene_restore;
	preview_restore_mode restore_mode = preview_restore_mode::off;
	bool study_water = false, study_overhead_eye = false;
	int water_study_operation = 0;
	preview_map_mode map_mode = preview_map_mode::political;
	bool diagnostic_mode() const { return unsigned(map_mode) >= 2; }
	// EU4's map-mode bar modes are drawn like political, on the lit terrain with their stripes; Mercator's own
	// diagnostic modes stay flat.
	bool lit_mode() const {
		using mode = preview_map_mode;
		return !diagnostic_mode() || map_mode == mode::religions || map_mode == mode::trade || map_mode == mode::goods ||
			map_mode == mode::cultures || map_mode == mode::empire || map_mode == mode::relations || map_mode == mode::coalition ||
			map_mode == mode::institutions || map_mode == mode::dynasty;
	}
	// Mercator's own diagnostic modes are drawn flat, without water, rivers, trees, objects or names. EU4 draws its map
	// bar modes with the whole scene, as political.
	bool flat_mode() const { return !lit_mode(); }
	bool terrain_available() const { return map_layers[0] && map_layers[1]; }
	preview_clock clock;
	std::vector<unsigned char> development_pixels, government_pixels;
	uint32_t development_width = 0, development_height = 0, government_width = 0, government_height = 0;
	std::filesystem::path preview_save;
	preview_graphics_settings graphics;
	std::filesystem::path graphics_settings_path;
	wchar_t const* calendar_status = L"";
	RECT windowed{};
	int dock() const { return frontend.active ? 0 : controls.dock_height(!data.synthetic); }
	GLuint program = 0, palette = 0, elements = 0;
	GLuint surface_program = 0;
	std::array<GLuint, 2> surface_inputs{};
	GLuint occupation_palette = 0, occupation_mask = 0, border_owners = 0;
	std::array<GLuint, 2> border_material{};
	// EU4's border textures (diffuse, data) per preview_boundaries::eu4_strip_set: border0, border1, border6, border7.
	std::array<std::array<GLuint, 2>, 4> eu4_border_materials{};
	std::array<GLint, 2> border_last_level{};
	bool border_mip_filtering = true;
	GLuint visibility_program = 0, visibility_texture = 0, visibility_scene = 0;
	glm::ivec2 visibility_scene_size{};
	preview_visibility_state visibility;
	unsigned draw_calls = 0;
	int width = 1100, height = 590;
	bool exit = false, dragging = false;
	POINT last{};
	std::optional<glm::vec2> drag_anchor;
	uint16_t selected = 0;
	int selected_army = -1;            // index into data.catalog.armies, -1 when none (the troop panel's army)
	std::vector<int> selected_armies;  // every selected army (a drag box can select several); selected_army is the first
	std::optional<POINT> box_start;    // left button pressed on the map: where, for EU4's drag selection box
	POINT box_end{};
	bool boxing = false;               // the drag has moved far enough to be a selection box
	// Battle dice: 1444, or MERCATOR_BATTLE_SEED=<n>, or MERCATOR_SEED=<n> (which sets every dice of the run; see preview_seed_salt).
	std::mt19937 military_dice{preview_dice_seed("MERCATOR_BATTLE_SEED", 1u)};
	// Event rolls: a fixed seed, or MERCATOR_EVENT_SEED=<n> (for measuring how much a comparison with a save moves with the dice).
	std::mt19937 event_dice{preview_dice_seed("MERCATOR_EVENT_SEED", 0u)};
	std::mt19937 ai_spend_dice{preview_dice_seed("MERCATOR_AI_SPEND_SEED", 4u)}; // the AI power spending's draws
	std::mt19937 ai_build_dice{preview_dice_seed("MERCATOR_AI_BUILD_SEED", 5u)}; // the AI building spender's schedule draws
	std::mt19937 ai_war_dice{preview_dice_seed("MERCATOR_AI_WAR_SEED", 2u)};
	std::mt19937 ai_rival_dice{preview_dice_seed("MERCATOR_AI_RIVAL_SEED", 7u)}; // the rival picks (eu4_preview_ai_rivals.hpp)
	std::mt19937 ai_alliance_dice{preview_dice_seed("MERCATOR_AI_ALLIANCE_SEED", 3u)}; // the alliance pass's 1-in-5 candidate rolls // the AI war tick's own draws, so other dice keep their sequence
	std::mt19937 colony_dice{preview_dice_seed("MERCATOR_COLONY_SEED", 6u)}; // colony settler rolls (eu4_preview_colonies.hpp)
	unsigned event_months = 0; // months since the start, for the on_actions pulses

	~preview() {
		if(hwnd && state.open_gl.context) {
			auto& raster = state.map_state.map_data;
			glUseProgram(0);
			glDeleteProgram(program);
			glDeleteProgram(surface_program);
			glDeleteTextures(GLsizei(surface_inputs.size()), surface_inputs.data());
			glDeleteProgram(marker_program);
			glDeleteProgram(visibility_program);
			glDeleteTextures(1, &visibility_texture);
			glDeleteTextures(1, &visibility_scene);
			frontend.release();
			labels.release();
			boundaries.release();
			relief.release();
			glDeleteTextures(GLsizei(ground_textures.size()), ground_textures.data());
			models.release();
			glDeleteVertexArrays(1, &marker_vao);
			glDeleteBuffers(1, &marker_vbo);
			glDeleteTextures(GLsizei(map_layers.size()), map_layers.data());
			glDeleteTextures(GLsizei(seasonal_palettes.size()), seasonal_palettes.data());
			glDeleteTextures(1, &winter_field);
			glDeleteTextures(1, &snow_noise);
			glDeleteTextures(1, &wave_normal);
			glDeleteTextures(1, &wave_noise);
			glDeleteTextures(1, &underwater_tile);
			glDeleteTextures(1, &reflection);
			refraction.release();
			scene_restore.release();
			glDeleteTextures(1, &tree_tint);
			glDeleteTextures(1, &tree_season);
			glDeleteTextures(1, &palette);
			glDeleteTextures(1, &occupation_palette);
			glDeleteTextures(1, &occupation_mask);
			glDeleteTextures(1, &border_owners);
			glDeleteTextures(GLsizei(border_material.size()), border_material.data());
			for(auto& pair : eu4_border_materials) glDeleteTextures(GLsizei(pair.size()), pair.data());
			glDeleteBuffers(1, &elements);
			glDeleteTextures(1, &raster.textures[0]);
			raster.textures[0] = 0;
			glDeleteVertexArrays(map::display_data::vo_count, raster.vao_array);
			glDeleteBuffers(map::display_data::vo_count, raster.vbo_array);
			std::fill_n(raster.vao_array, map::display_data::vo_count, 0);
			std::fill_n(raster.vbo_array, map::display_data::vo_count, 0);
			ogl::shutdown_opengl(state);
		}
		if(hwnd) {
			ReleaseDC(hwnd, state.win_ptr->opengl_window_dc);
			DestroyWindow(hwnd);
		}
		state.win_ptr.reset();
	}

	void update_label() {
		const auto date = state.current_date.to_ymd(state.start_date);
		if(frontend.active) {
			constexpr std::array months{L"January", L"February", L"March", L"April", L"May", L"June",
				L"July", L"August", L"September", L"October", L"November", L"December"};
			ui_date = std::to_wstring(date.day) + L" " + months.at(date.month - 1) + L" " + std::to_wstring(date.year);
			frontend.invalidate();
			return;
		}
		const auto pad = [](unsigned v) { return (v < 10 ? L"0" : L"") + std::to_wstring(v); };
		auto text = std::to_wstring(date.year) + L"-" + pad(date.month) + L"-" + pad(date.day) + L"  |  ";
		const bool profile = !data.synthetic && country_panel && country;
		if(profile) {
			const auto& entry = data.catalog.countries.at(country);
			text += entry.label;
			if(entry.capital && !data.catalog.province_name(entry.capital).empty()) text += L" | Capital " + data.catalog.province_name(entry.capital);
			text += L"\r\n" + entry.profile;
		} else if(!selected || data.synthetic) {
			text += data.info.at(selected);
		} else {
			const auto& catalog = data.catalog;
			const auto& detail = data.info.at(selected);
			const auto offset = catalog.owner_text_offsets.at(selected);
			const auto owner = catalog.owners.at(selected);
			const auto controller = catalog.controllers.at(selected);
			text.append(detail, 0, offset);
			text += owner ? catalog.countries.at(owner).label : L"No owner";
			if(owner && controller && controller != owner)
				text += L" | Controlled by " + simple_fs::utf8_to_native(catalog.countries.at(controller).tag);
			text.append(detail, offset);
		}
		text += L"\r\nClick to select | Middle drag / arrows: pan | Wheel: zoom | Home: fit";
		if(data.synthetic) text += L" | Space: advance day | S/L: save/load in memory";
		else {
			const auto& entry = data.catalog.countries.at(country);
			text += L" | F11: fullscreen";
			if(terrain_available()) text += terrain ? L" | M: political" : L" | M: terrain";
			text += L" | F2: modes";
			if(diagnostic_mode()) {
				text += L" | " + std::wstring(preview_map_mode_names[unsigned(map_mode)]);
				const auto sea = province::to_map_id(state.province_definitions.first_sea_province);
				if(selected && (!sea || selected < sea)) {
					constexpr std::array climates{L"Temperate", L"Tropical", L"Arid", L"Arctic"};
					constexpr std::array severity{L"None", L"Mild", L"Normal", L"Severe"};
					if(map_mode == preview_map_mode::climate) text += L" / " + std::wstring(climates[data.catalog.climate_zones.at(selected)]);
					if(map_mode == preview_map_mode::winter) text += L" / " + std::wstring(severity[data.catalog.winter_zones.at(selected)]);
					if(map_mode == preview_map_mode::monsoon) text += L" / " + std::wstring(severity[data.catalog.monsoon_zones.at(selected)]);
				}
			}
			if(captions_loaded) text += L" | N: names";
			text += L" | B: borders";
			if(relief.available()) text += L" | G: relief";
			text += perspective_view ? L" | P: overhead" : L" | P: perspective";
			if(sites) {
				text += state.map_state.zoom < 6.f ? L" | Zoom in to see sites" : L" | Sites: city, port, fort";
				if(!data.catalog.models.empty()) text += show_models ? L" | O: hide models" : L" | O: show models";
				if(!data.catalog.foliage.empty()) text += L" | V: trees";
			}
			SetWindowTextW(controls.map_mode, terrain ? L"Political" : L"Terrain");
			EnableWindow(controls.map_mode, terrain_available());
			if(!profile) {
				text += L"\r\n" + (country ? L"Selected country: " + entry.label + L" | " + std::to_wstring(entry.owned) + L" owned land provinces"
					: L"Choose a country or select the owner of a province.");
				if(entry.capital && !data.catalog.province_name(entry.capital).empty())
					text += L" | Capital " + data.catalog.province_name(entry.capital);
			}
			text += L"\r\nCalendar ";
			text += clock.running ? L"running" : L"paused";
			text += L" | Speed " + std::to_wstring(clock.speed) + L"/" + std::to_wstring(preview_clock::max_speed);
			text += calendar_status;
			SetWindowTextW(controls.play, clock.running ? L"Pause calendar" : L"Run calendar");
			EnableWindow(controls.slower, clock.speed > 1);
			EnableWindow(controls.faster, clock.speed < preview_clock::max_speed);
			EnableWindow(controls.save, !preview_save.empty());
			EnableWindow(controls.load, !preview_save.empty());
			const auto owner = data.catalog.owners.at(selected);
			controls.display_flag(data.catalog, profile ? country : owner ? owner : country);
			controls.display_development(data.catalog, profile ? uint16_t(0) : selected);
			ShowWindow(controls.government_icon, profile && controls.government_bitmap ? SW_SHOWNA : SW_HIDE);
			EnableWindow(controls.country_view, country != 0);
			SetWindowTextW(controls.country_view, profile ? L"Province" : L"Country");
			EnableWindow(controls.owner, owner != 0);
		}
		SetWindowTextW(panel, text.c_str());
	}

	void resize(int w, int h) {
		width = std::max(1, w);
		height = std::max(1, h - dock());
		if(frontend.active) frontend.resize(width, height, controls.dpi);
		if(panel) {
			controls.layout(panel, width, height, !data.synthetic);
			state.map_state.zoom = std::max(state.map_state.zoom, fit_zoom());
		}
	}
	void resize_client() {
		RECT rect{};
		GetClientRect(hwnd, &rect);
		resize(rect.right, rect.bottom);
	}
	void set_dpi(UINT dpi) {
		controls.dpi = dpi ? dpi : 96;
		controls.set_font(panel);
		if(!data.synthetic) {
			controls.display_flag(data.catalog, controls.flag_country, true);
			controls.refresh_development_icon(development_pixels, development_width, development_height);
			refresh_government();
		}
		resize_client();
	}
	void toggle_fullscreen() {
		const auto visible = GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE;
		if(!fullscreen) {
			MONITORINFO monitor{sizeof(MONITORINFO)};
			if(!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;
			GetWindowRect(hwnd, &windowed);
			SetWindowLongPtrW(hwnd, GWL_STYLE, WS_POPUP | WS_CLIPCHILDREN | visible);
			const auto& r = monitor.rcMonitor;
			SetWindowPos(hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
				SWP_FRAMECHANGED | SWP_NOACTIVATE);
		} else {
			SetWindowLongPtrW(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | visible);
			SetWindowPos(hwnd, nullptr, windowed.left, windowed.top, windowed.right - windowed.left,
				windowed.bottom - windowed.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
		}
		fullscreen = !fullscreen;
		resize_client();
	}
	void choose_country(unsigned id, bool focus_capital = true) {
		if(id >= data.catalog.countries.size()) return;
		country = id;
		const auto& entry = data.catalog.countries[id];
		state.local_player_nation = entry.nation;
		controls.combo_select(id);
		if(frontend.active) frontend.select(id);
		if(focus_capital && entry.capital) {
			selected = entry.capital;
			state.map_state.set_selected_province(province::from_map_id(selected));
			state.map_state.pos = capital_camera_target(id);
			// EU4 starts on the capital: FUN_14081af10 sends the camera (FUN_14109d140) to the capital's map position at
			// height DAT_141dc1904 = 310, its eye 30 units south (camera_tilt 100 x 0.3). camera_pose turns that height into
			// EU4's perspective camera.
			constexpr float eu4_start_height = 310.f;
			state.map_state.zoom = std::max(fit_zoom(), eu4_zoom_for_height(eu4_start_height));
		}
		update_label();
	}
	// The capital's camera target: its province template position, not its city. FUN_14081af10 reads country +0x14b0
	// (capital) +0x28 (template) +0xa0, two shorts that FUN_140a40d10 sets to the integer pixel centroid
	// (catalog.province_centroids). Checked on mm_2_political: the city put the map 17 px low and 8 px left; this
	// leaves it about 7 px high and 2 px left, one map unit north. The row numbering of the template's pixel runs
	// (bottom row 0 or 1) was not traced, so the unit stays open rather than being fitted.
	glm::vec2 capital_camera_target(unsigned id) const {
		const auto& entry = data.catalog.countries[id];
		const auto& centroids = data.catalog.province_centroids;
		if(entry.capital >= centroids.size() || centroids[entry.capital].x < 0.f) return entry.position;
		const auto& raster = state.map_state.map_data;
		return centroids[entry.capital] / glm::vec2{float(raster.size_x), float(raster.size_y)};
	}
	float fit_zoom() const {
		const auto& raster = state.map_state.map_data;
		return 0.96f * std::min(1.f, float(width) * raster.size_y / (float(height) * raster.size_x));
	}
	void fit() {
		zoom_target = 0.f;
		state.map_state.pos = {0.5f, 0.5f};
		state.map_state.zoom = fit_zoom();
	}
	// EU4's eye stands camera_tilt x 0.3 map units south of its target (FUN_14109d140); camera_tilt defaults to 100
	// (FUN_140ad2380), as in the captures' settings.
	static constexpr float eu4_camera_back = 100.f * .3f;
	// EU4's main menu camera (common/defines.lua NFrontend): the eye at FRONTEND_POS (x, height, z) looking at
	// FRONTEND_LOOK on the ground, z counting map rows from the bottom; so it stands LOOK_Z - POS_Z south of its target.
	// The menu shows the terrain map without names, buildings or units (D:/eu4_ui_runs/fe_mainmenu.png, measured). Not
	// modelled: the slow rotation about CAMERA_LOOKAT once the menu has been open TIME_UNTIL_ROTATE seconds.
	float menu_camera_back = 19.f;
	struct map_before_menu { preview_map_mode mode; glm::vec2 pos; float zoom; };
	std::optional<map_before_menu> before_menu;
	void open_main_menu() {
		frontend.open_main_menu();
		if(!frontend.in_main_menu()) return;
		auto& camera = state.map_state;
		if(!before_menu) before_menu = map_before_menu{map_mode, camera.pos, camera.zoom};
		if(!data.synthetic) {
			auto const& defines = data.catalog.defines;
			const auto& raster = camera.map_data;
			const float look_x = float(defines.get("NFrontend.FRONTEND_LOOK_X", 2958.0));
			const float look_z = float(defines.get("NFrontend.FRONTEND_LOOK_Z", 1519.0));
			const float eye_y = float(defines.get("NFrontend.FRONTEND_POS_Y", 900.0));
			const float eye_z = float(defines.get("NFrontend.FRONTEND_POS_Z", 1500.0));
			menu_camera_back = look_z - eye_z;
			zoom_target = 0.f;
			camera.pos = {look_x / float(raster.size_x), 1.f - look_z / float(raster.size_y)};
			if(eye_y > 0.f) camera.zoom = eu4_zoom_for_height(eye_y);
			if(terrain_available()) { select_map_mode(preview_map_mode::terrain); terrain_mix = 1.f; } // no fade: the menu opens on it
		}
		update_label();
	}
	void leave_main_menu() {
		frontend.leave_main_menu();
		if(before_menu) {
			auto& camera = state.map_state;
			zoom_target = 0.f;
			camera.pos = before_menu->pos;
			camera.zoom = before_menu->zoom;
			// EU4's country selection looks at the start bookmark's `center` province (common/bookmarks) from the menu's
			// height, NFrontend.FRONTEND_POS_Y, its target 21 map units south of that province's city. Both measured on
			// D:/eu4_ui_runs/fe_lobby.png against Mercator's render (coastline fit: equal scale at that height, the
			// offset to a unit); the offset's source in eu4.exe was not traced.
			if(data.catalog.bookmark_center && !data.synthetic) {
				constexpr float lobby_target_south = 21.f; // map units, measured
				const float eye_y = float(data.catalog.defines.get("NFrontend.FRONTEND_POS_Y", 900.0));
				camera.pos = *data.catalog.bookmark_center + glm::vec2{0.f, lobby_target_south / float(camera.map_data.size_y)};
				if(eye_y > 0.f) camera.zoom = eu4_zoom_for_height(eye_y);
			}
			if(map_mode != before_menu->mode) select_map_mode(before_menu->mode);
			terrain_mix = terrain ? 1.f : 0.f;
			before_menu.reset();
		}
		update_label();
	}
	float eu4_zoom_for_height(float eye_height) const {
		return float(state.map_state.map_data.size_y) / (2.f * preview_camera::eu4_tan_half_fov * eye_height);
	}
	// The EU4 camera's eye height, when the view uses it (camera_pose); nothing otherwise.
	std::optional<float> eu4_camera_height() const {
		if(reference_camera || !frontend.active || !perspective_view || data.synthetic) return std::nullopt;
		return float(state.map_state.map_data.size_y) / (2.f * preview_camera::eu4_tan_half_fov * state.map_state.zoom);
	}
	// Whether the map objects (cities, forts, ports, armies and their counters) show. Under EU4's camera always: no
	// camera-height test was found for them. DRAW_DETAILED_CUTOFF's alpha (FUN_1410a59a0 +0x640) feeds the terrain
	// (FUN_1412e6890), border (FUN_1412e0e40) and name layers, not the objects. The map code's other reads of the eye
	// height (+0x680, 0x141300000-0x141420000) are stores, address-ofs, or GUI windows' min/max height
	// (FUN_1414058c0). EU4's captures show them at 310 (mm_*) and higher (ref3440/03_province_window). Mercator's own
	// camera keeps its zoom threshold.
	bool detailed_view() const {
		if(eu4_camera_height()) return true;
		return state.map_state.zoom >= preview_meshes::minimum_zoom;
	}
	preview_camera camera_pose() const {
		if(reference_camera) return *reference_camera;
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		// In EU4's interface the perspective view is EU4's camera (preview_camera::eu4); the zoom sets its height.
		if(frontend.active && perspective_view && !data.synthetic)
			return preview_camera::eu4({float(raster.size_x), float(raster.size_y)}, {float(width), float(height)},
				float(raster.size_y) / (2.f * preview_camera::eu4_tan_half_fov * camera.zoom),
				frontend.in_main_menu() ? menu_camera_back : eu4_camera_back);
		return {camera_settings, {float(raster.size_x), float(raster.size_y)}, {float(width), float(height)},
			camera.zoom, terrain_amount() * relief.peak(), perspective_view};
	}
	void pan(float dx, float dy) {
		auto& camera = state.map_state;
		const auto pose = camera_pose();
		const auto center = pose.viewport * .5f;
		const auto shift = pose.at_height(center + glm::vec2(dx, dy) * pose.viewport.y, 0.) - pose.at_height(center, 0.);
		const auto moved = camera.pos + glm::vec2(shift / glm::dvec2(pose.size));
		camera.pos = {glm::mod(moved.x, 1.f), std::clamp(moved.y, 0.f, 1.f)};
	}
	void pin_anchor(glm::vec2 anchor, glm::vec2 pixel) {
		const auto pose = camera_pose();
		const float amount = terrain_amount();
		const double elevation = amount > 0.f ? amount * relief.at(anchor.x, anchor.y) : 0.;
		const auto world_offset = pose.at_height(pixel, elevation) / glm::dvec2(pose.size);
		const auto center = glm::dvec2(anchor) - world_offset;
		state.map_state.pos = {float(center.x - std::floor(center.x)), float(std::clamp(center.y, 0., 1.))};
	}
	void toggle_camera() {
		const glm::ivec2 middle{width / 2, height / 2};
		const auto anchor = map_under_cursor(middle.x, middle.y);
		perspective_view = !perspective_view;
		if(anchor) pin_anchor(*anchor, glm::vec2(middle) + .5f);
		update_label();
	}
	// The mouse wheel eases the camera toward its target zoom, as EU4's does, keeping the map point under the cursor
	// pinned; each further notch moves the target.
	void zoom_smoothly(float multiplier, int x, int y) {
		auto& level = state.map_state.zoom;
		if(zoom_target <= 0.f) zoom_target = level;
		zoom_target = std::clamp(zoom_target * multiplier, fit_zoom(), preview_camera::closest_zoom);
		zoom_anchor = map_under_cursor(x, y);
		zoom_cursor = {x + .5f, y + .5f};
	}
	void ease_zoom(float seconds) {
		if(zoom_target <= 0.f) return;
		auto& level = state.map_state.zoom;
		const float ease = 1.f - std::exp(-seconds / .12f);
		level = std::exp(glm::mix(std::log(level), std::log(zoom_target), ease));
		if(std::abs(std::log(level / zoom_target)) < .002f) {
			level = zoom_target;
			zoom_target = 0.f;
		}
		if(zoom_anchor) pin_anchor(*zoom_anchor, zoom_cursor);
		if(sites) update_label();
	}
	void zoom(float multiplier, int x = -1, int y = -1) {
		zoom_target = 0.f;
		const auto anchor = map_under_cursor(x, y);
		auto& level = state.map_state.zoom;
		level = std::clamp(level * multiplier, fit_zoom(), preview_camera::closest_zoom);
		if(anchor) pin_anchor(*anchor, {x + .5f, y + .5f});
	}
	// The height FUN_140a412b0 gives a map icon: the heightmap code at the anchor's column in row 0 of EU4's height buffer
	// (the call passes row 0, `xor r8d, r8d`; FUN_140890540 indexes column + width x row; row 0 is the north edge, as
	// pdxmap.shader flips v), x 0.2 (DAT_141dc1540), at least 19 (DAT_141dc1840, sea level), plus 2 (DAT_141dc1728). In
	// Mercator's surface units, which put sea level at the relief's coast datum.
	float map_icon_height(float anchor_x) const {
		const auto columns = relief.heights.empty() ? 0u : unsigned(map_size_texels().x);
		const float code = columns ? float(relief.heights[std::min(unsigned(std::max(anchor_x + .5f, 0.f)), columns - 1)]) : 0.f;
		return std::max(preview_height_code_scale * (code - float(relief.coast_height())), 0.f) + 2.f;
	}
	float terrain_amount_at(float zoom) const {
		if(!raised_terrain || !relief.available()) return 0.f;
		return std::clamp((zoom - 3.f) / 9.f, 0.f, 1.f);
	}
	float terrain_amount() const { return terrain_amount_at(state.map_state.zoom); }
	std::optional<glm::vec2> map_under_cursor(int x, int y, preview_camera const& pose) {
		if(x < 0 || x >= width || y < 0 || y >= height) return std::nullopt;
		auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		if(pose.perspective) {
			auto ray = pose.screen_ray({x + .5f, y + .5f});
			ray.origin += glm::dvec3(glm::dvec2(camera.pos) * glm::dvec2(pose.size), 0.);
			return relief.intersect(ray, pose.size, terrain_amount(), pose.near_plane, pose.far_plane);
		}
		glm::vec2 uv{};
		camera.screen_to_map({float(x) + 0.5f, float(y) + 0.5f}, {float(width), float(height)}, map::map_view::flat, uv);
		uv.x = glm::mod(uv.x, 1.f);
		const auto displacement = terrain_amount();
		if(displacement > 0.f) uv.y = relief.unproject_y(uv.x, uv.y, displacement / raster.size_y);
		if(uv.y < 0.f || uv.y >= 1.f) return std::nullopt;
		return uv;
	}
	std::optional<glm::vec2> map_under_cursor(int x, int y) {
		return map_under_cursor(x, y, camera_pose());
	}
	uint16_t pick(int x, int y, preview_camera const& pose) {
		const auto uv = map_under_cursor(x, y, pose);
		return uv ? province_at(*uv) : 0;
	}
	// Each port's sea zone: the sea province under its port position (map/positions.txt), as EU4 gives every coastal
	// province one port zone (+0x550); a position not on an adjacent sea zone takes the nearest adjacent one.
	void assign_port_seas() {
		auto& c = data.catalog;
		c.port_sea.assign(c.owners.size(), 0);
		size_t on_water = 0, ports = 0;
		for(size_t p = 1; p < c.port_sea.size() && p < c.port_positions.size() && p < c.neighbors.size(); ++p) {
			if(c.port_positions[p].x < 0.f || p >= c.province_profiles.size() || !c.province_profiles[p].coastal) continue;
			++ports;
			const auto under = province_at(c.port_positions[p]);
			if(under < c.water_province.size() && c.water_province[under] && std::ranges::find(c.neighbors[p], under) != c.neighbors[p].end()) {
				c.port_sea[p] = under;
				++on_water;
			} else {
				// On land (the position sits on the coast): the adjacent sea zone whose unit position is nearest it.
				float best = 1e9f;
				for(const auto q : c.neighbors[p])
					if(q < c.water_province.size() && c.water_province[q]) {
						const float d = q < c.army_positions.size() && c.army_positions[q].x >= 0.f ? glm::distance(c.army_positions[q], c.port_positions[p]) : 1e8f;
						if(d < best) { best = d; c.port_sea[p] = q; }
					}
			}
		}
		c.port_sea_matched = on_water;
		c.port_sea_ports = ports;
	}
	uint16_t province_at(glm::vec2 uv) const {
		const auto& raster = state.map_state.map_data;
		const auto px = std::min(unsigned(uv.x * raster.size_x), raster.size_x - 1);
		const auto py = std::min(unsigned(uv.y * raster.size_y), raster.size_y - 1);
		return raster.province_id_map[size_t(py) * raster.size_x + px];
	}
	uint16_t pick(int x, int y) { return pick(x, y, camera_pose()); }
	bool open_diplomacy_at(int x, int y) {
		if(!frontend.playing_country()) return false;
		const auto id = pick(x, y);
		const auto owner = id && id < data.catalog.owners.size() ? data.catalog.owners[id] : 0u;
		if(!owner || (first_water_id() && id >= first_water_id())) return false;
		frontend.open_diplomacy(owner);
		return true;
	}
	unsigned first_water_id() const { return province::to_map_id(state.province_definitions.first_sea_province); }
	glm::vec2 map_size_texels() const {
		return {float(state.map_state.map_data.size_x), float(state.map_state.map_data.size_y)};
	}
	// Where an army stands on screen: its province's army position, or between provinces while it moves.
	std::optional<POINT> army_screen_point(preview_army const& army) const {
		auto const& positions = data.catalog.army_positions;
		if(army.units.empty() || army.location >= positions.size()) return std::nullopt;
		if(visibility.active() && visibility.unseen(army.location)) return std::nullopt; // hidden by the fog of war
		if(preview_army_anchor(data.catalog, army, army.location).x < 0.f) return std::nullopt;
		glm::vec2 at = army_visual_at(army);
		// Battle sides stand apart as the models do (world_preview_mesh_win.hpp).
		if(army.state == preview_army::activity::fighting && army.battle < data.catalog.battles.size()) {
			auto const& attackers = data.catalog.battles[army.battle].attacker.armies;
			const auto index = unsigned(&army - data.catalog.armies.data());
			at.x += (std::ranges::find(attackers, index) != attackers.end() ? -1.4f : 1.4f) / map_size_texels().x;
		} else if(army.state != preview_army::activity::moving) {
			// Side by side with the other stacks in the province (world_preview_mesh_win.hpp).
			unsigned slot = 0;
			for(auto const& other : data.catalog.armies) {
				if(&other == &army) break;
				if(!other.units.empty() && other.location == army.location && other.state != preview_army::activity::moving &&
						other.state != preview_army::activity::fighting) ++slot;
			}
			at.x += slot * preview_army_slot_texels / map_size_texels().x;
		}
		return screen(at.x, at.y);
	}
	// Armies are drawn (models and counters) only close in; elsewhere a click always reaches the province.
	bool armies_drawn() const {
		return frontend.active && sites && show_models && detailed_view();
	}
	// The army under the cursor: on its counter's plate or on the soldier's body (about 0.8 texels either side of its
	// ground point and six texels up). Everywhere else, including the rest of the province it stands in, the click
	// selects the province.
	int army_at(int x, int y) const {
		if(!armies_drawn()) return -1;
		const float ppt = camera_pose().pixels_per_texel;
		const float tall = 6.f * ppt, wide = std::max(4.f, .8f * ppt);
		const auto slots = preview_army_slots(data.catalog);
		int best = -1;
		float best_distance = std::numeric_limits<float>::infinity();
		for(size_t i = 0; i < data.catalog.armies.size(); ++i) {
			const auto point = army_screen_point(data.catalog.armies[i]);
			if(!point) continue;
			const float dx = float(x - point->x), dy = float(point->y - y);
			// The counter (world_preview_ui_win.hpp draw_army_counters): its plate spans 56 x 28 layout units centred under
			// the army (a fleet's, navy_mapicon, 22 units left of that), stepped down by its slot.
			const long plate_top = point->y + controls.scale(3) + long(slots[i]) * controls.scale(22);
			const float plate_dx = dx + (data.catalog.armies[i].navy ? float(controls.scale(22)) : 0.f);
			const bool on_counter = std::abs(plate_dx) <= controls.scale(30) && y >= plate_top && y <= plate_top + controls.scale(28);
			const bool on_model = std::abs(dx) <= wide && dy >= 0.f && dy <= tall;
			if(!on_counter && !on_model) continue;
			const float d = on_counter ? 0.f : std::abs(dx) + std::abs(dy - tall * .5f);
			if(d < best_distance) { best_distance = d; best = int(i); }
		}
		return best;
	}
	// EU4's drag selection: every army of the player's with its ground point inside the box.
	void select_box(POINT a, POINT b) {
		const auto player = frontend.playing_country();
		if(!player || !armies_drawn()) return;
		const RECT box{std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
		selected_armies.clear();
		for(size_t i = 0; i < data.catalog.armies.size(); ++i) {
			auto const& army = data.catalog.armies[i];
			if(army.owner != player || army.units.empty()) continue;
			if(const auto point = army_screen_point(army); point && PtInRect(&box, *point)) selected_armies.push_back(int(i));
		}
		selected_army = selected_armies.empty() ? -1 : selected_armies.front();
		frontend.selected_army = selected_army;
		frontend.selected_count = unsigned(selected_armies.size());
		frontend.selected_list = selected_armies;
		if(selected_army >= 0) frontend.close_province();
		play_select_sound(selected_army);
		frontend.invalidate();
	}
	// The selection box outline, drawn over the map (scissored clears: two pixels wide, EU4's pale gold).
	void draw_selection_box() {
		if(!boxing || !box_start) return;
		const int left = std::clamp(int(std::min(box_start->x, box_end.x)), 0, width - 1), right = std::clamp(int(std::max(box_start->x, box_end.x)), 0, width - 1);
		const int top = std::clamp(int(std::min(box_start->y, box_end.y)), 0, height - 1), bottom = std::clamp(int(std::max(box_start->y, box_end.y)), 0, height - 1);
		const bool had_scissor = glIsEnabled(GL_SCISSOR_TEST);
		glEnable(GL_SCISSOR_TEST);
		glClearColor(237.f / 255.f, 207.f / 255.f, 146.f / 255.f, 1.f);
		const auto edge = [&](int x0, int y0, int x1, int y1) {
			glScissor(x0, height - 1 - y1, std::max(1, x1 - x0 + 1), std::max(1, y1 - y0 + 1));
			glClear(GL_COLOR_BUFFER_BIT);
		};
		edge(left, top, right, top + 1);
		edge(left, bottom - 1, right, bottom);
		edge(left, top, left + 1, bottom);
		edge(right - 1, top, right, bottom);
		if(!had_scissor) glDisable(GL_SCISSOR_TEST);
	}
	// Right click with an army selected: march (or sail) it to the province under the cursor.
	bool order_selected_army(int x, int y) {
		if(selected_army < 0 || size_t(selected_army) >= data.catalog.armies.size()) return false;
		const auto target = pick(x, y);
		if(!target) return false;
		if(selected_armies.empty()) selected_armies.push_back(selected_army);
		// EU4's move order (FUN_140d429e0) sounds for each of the player's units ordered: army_move or navy_move when a
		// path is found, illegal_moveorder when not. One interface sound plays at a time, so the last unit's is heard.
		std::string sound;
		const auto player = unsigned(frontend.playing_country());
		for(const auto army : selected_armies) {
			if(army < 0 || size_t(army) >= data.catalog.armies.size()) continue;
			preview_order_move(data.catalog, unsigned(army), target, map_size_texels());
			auto const& unit = data.catalog.armies[size_t(army)];
			if(player && unit.owner == player) sound = unit.path.empty() ? "illegal_moveorder" : unit.navy ? "navy_move" : "army_move";
		}
		play_unit_sound(sound);
		frontend.invalidate();
		return true;
	}
	// A unit's sound: selection (FUN_140d41b60: army_click, boat_click for a fleet, skipped while the same sound still
	// plays) and move orders (above).
	std::array<unsigned, 114> alert_cycle{}; // the alerts that cycle through a list: the next one to show
	std::string last_unit_sound; // the last one chosen (tests read it; hidden-window runs are silent)
	void play_unit_sound(std::string const& sound) {
		if(sound.empty()) return;
		last_unit_sound = sound;
		if(preview_ui_trace()) std::fprintf(stderr, "ui sound %s\n", sound.c_str());
		play_named_sound(sound);
	}
	void play_select_sound(int army) {
		if(army < 0 || size_t(army) >= data.catalog.armies.size()) return;
		const std::string sound = data.catalog.armies[size_t(army)].navy ? "boat_click" : "army_click";
		if(const auto found = click_players.find(sound); found != click_players.end() && playing_click == &found->second && found->second.is_playing()) return;
		play_unit_sound(sound);
	}
	void select(int x, int y) {
		if(frontend.in_main_menu()) return; // EU4's main menu takes no map clicks
		if(x >= 0 && x < width && y >= 0 && y < height) country_panel = false;
		// While playing, an army under the cursor takes the click; otherwise the province does and the army selection
		// clears. In the country selection a click always chooses the country.
		if(const int army = frontend.playing_country() ? army_at(x, y) : -1; army >= 0) {
			selected_army = army;
			selected_armies = {army};
			frontend.selected_army = army;
			frontend.selected_count = 1;
			// As in EU4, selecting an army closes the province view; the troop panel takes its place.
			frontend.close_province();
			play_select_sound(army);
			frontend.invalidate();
			return;
		}
		selected_army = -1;
		selected_armies.clear(); // the selection ring (and the order arrows) go with the selection
		frontend.selected_army = -1;
		frontend.selected_count = 0;
		selected = pick(x, y);
		if(visibility.concealed(selected)) selected = 0;
		// Sea and lake tiles are not selectable: a click on water clears the selection and opens no province window.
		if(selected && selected < data.catalog.province_profiles.size()) {
			const auto kind = data.catalog.province_profiles[selected].kind;
			if(kind == preview_province_kind::sea || kind == preview_province_kind::lake) selected = 0;
		}
		state.map_state.set_selected_province(province::from_map_id(selected));
		if(const auto player = frontend.playing_country()) {
			// FUN_14116e910: a province of the player's plays player_province, any other click_enemyprovince.
			if(selected) play_unit_sound(selected < data.catalog.owners.size() && data.catalog.owners[selected] == player ? "player_province" : "click_enemyprovince");
			if(selected) frontend.show_province();
			else frontend.close_province();
			update_label();
		} else if(frontend.active && selected && data.catalog.owners[selected]) {
			choose_country(data.catalog.owners[selected], false);
		} else update_label();
	}
	// The button's sound (sound/*.asset through the file overlay), played by Alice's DirectShow player at the asset's
	// volume times the user's master and interface volumes; one interface sound at a time, a new click cutting the last
	// short. A test run with a hidden window stays silent.
	// Music (preview_music_player). Outside a campaign (main menu, country selection) maintheme loops; songs.txt gives it
	// factor 0 in play with the comment "only played in mainscreen". In play, when a song ends the next is drawn at
	// random by its chance (songs.txt: modifier factors whose triggers hold for the player's country, base 1;
	// preview_ai_will_do), leaving out the song just played while another has weight. eu4.exe's draw is not traced:
	// the weighting follows the file's own form, and the repeat rule is a choice. Hidden-window runs stay silent.
	// MERCATOR_SOUND_LOG=<file>: each sound asked for, one name a line ("music <song>" for music), also in silent
	// hidden-window runs.
	static void log_sound(std::string const& line) {
		static std::ofstream sound_log = [] {
			wchar_t path[MAX_PATH]{};
			return GetEnvironmentVariableW(L"MERCATOR_SOUND_LOG", path, MAX_PATH) > 0 ? std::ofstream(std::filesystem::path(path)) : std::ofstream();
		}();
		if(sound_log.is_open()) sound_log << line << std::endl;
	}
	std::unique_ptr<preview_music_player> music;
	std::string music_song; // the song playing or last played
	std::mt19937 music_dice{std::random_device{}()}; // its own dice: music never moves the simulation's
	void update_music() {
		// A silent run opens no audio device: a chosen song counts as playing forever, so only the choices are logged.
		static const bool silent = GetEnvironmentVariableW(L"MERCATOR_HIDDEN_WINDOW", nullptr, 0) > 1;
		if(data.synthetic || data.catalog.songs.empty() || !hwnd) return;
		if(!silent && !music) music = std::make_unique<preview_music_player>();
		if(music && !music->ready()) return;
		const float volume = state.user_settings.master_volume * state.user_settings.music_volume;
		const auto player = unsigned(frontend.playing_country());
		auto const& songs = data.catalog.songs;
		const auto playing = [&] { return silent ? !music_song.empty() : music->playing(); };
		const auto play = [&](preview_catalog::song const& s) {
			music_song = s.name;
			log_sound("music " + s.name);
			if(music && !music->play(s.file, volume)) log_sound("music unreadable " + s.file.string());
		};
		if(!player) {
			const auto theme = std::ranges::find(songs, std::string("maintheme"), &preview_catalog::song::name);
			if(theme == songs.end()) return;
			if(music_song != theme->name || !playing()) play(*theme);
			else if(music) music->set_volume(volume);
			return;
		}
		if(playing() && music_song != "maintheme") { if(music) music->set_volume(volume); return; }
		auto const& catalog = data.catalog;
		const preview_trigger_scope scope{&catalog, player, int((catalog.start_days + int(catalog.today)) / 365)};
		std::vector<std::pair<double, size_t>> pool;
		double total = 0;
		for(size_t i = 0; i < songs.size(); ++i) {
			const double weight = songs[i].chance ? preview_ai_will_do(*catalog.event_documents[songs[i].document], songs[i].chance, scope) : 1.0;
			if(weight <= 0) continue;
			pool.emplace_back(weight, i);
			total += weight;
		}
		if(pool.size() > 1) {
			std::erase_if(pool, [&](auto const& entry) { return songs[entry.second].name == music_song; });
			total = 0;
			for(auto const& entry : pool) total += entry.first;
		}
		if(pool.empty()) { if(music) music->stop(); return; }
		double pick = std::uniform_real_distribution<double>(0.0, total)(music_dice);
		for(auto const& [weight, i] : pool) {
			if(pick < weight) { play(songs[i]); return; }
			pick -= weight;
		}
		play(songs[pool.back().second]);
	}
	std::unordered_map<std::string, sound::audio_instance> click_players;
	sound::audio_instance* playing_click = nullptr;
	void play_click(preview_ui_target target) { play_named_sound(frontend.click_sound_of(target)); }
	void play_named_sound(std::string const& name) {
		static const bool silent = GetEnvironmentVariableW(L"MERCATOR_HIDDEN_WINDOW", nullptr, 0) > 1;
		if(name.empty()) return;
		log_sound(name);
		if(silent) return;
		const auto found = data.catalog.sounds.find(name);
		if(found == data.catalog.sounds.end()) return;
		auto [player, made] = click_players.try_emplace(name, found->second.path.wstring());
		if(made) player->second.volume_multiplier = float(found->second.volume);
		if(playing_click && playing_click != &player->second) playing_click->stop();
		playing_click = &player->second;
		player->second.play(state.user_settings.master_volume * state.user_settings.interface_volume, false, hwnd);
	}
	void activate_ui(preview_ui_target target) {
		if(preview_ui_trace()) std::fprintf(stderr, "ui command action=%u argument=%u\n", unsigned(target.action), unsigned(target.argument));
		switch(target.action) {
		case preview_ui_action::country: choose_country(target.argument); break;
		case preview_ui_action::single_player: leave_main_menu(); break;
		case preview_ui_action::random_country: {
			// EU4's Random Nation: any country that holds land at the start.
			std::vector<unsigned> landed;
			for(unsigned i = 1; i < data.catalog.countries.size(); ++i) if(data.catalog.countries[i].owned) landed.push_back(i);
			if(!landed.empty()) {
				static std::mt19937 pick{std::random_device{}()};
				choose_country(landed[std::uniform_int_distribution<size_t>(0, landed.size() - 1)(pick)]);
			}
			break;
		}
		case preview_ui_action::main_menu: open_main_menu(); break;
		case preview_ui_action::fit: fit(); break;
		case preview_ui_action::terrain: switch_map_mode(); break;
		case preview_ui_action::calendar: use_calendar(); break;
		case preview_ui_action::slower: change_speed(-1); break;
		case preview_ui_action::faster: change_speed(1); break;
		case preview_ui_action::campaign:
			if(country) {
				clock.pause(true);
				// The player's country is not the AI's: it loses ai_nation's extra diplomat.
				if(country < data.catalog.countries.size()) data.catalog.countries[country].diplomats -= data.catalog.ai_nation_diplomats;
				frontend.enter_campaign(country);
				// MERCATOR_LOCAL_SEAT=TAG: this client is another human seat. The chosen country stays the authoritative
				// primary; the seat is marked human (its events go to seat_events) and the interface shows and commands it.
				if(char seat_tag[16] = {}; GetEnvironmentVariableA("MERCATOR_LOCAL_SEAT", seat_tag, sizeof(seat_tag)) && *seat_tag) {
					const auto seat = std::ranges::find(data.catalog.countries, std::string(seat_tag), &preview_country::tag);
					const auto seat_id = unsigned(seat - data.catalog.countries.begin());
					if(seat != data.catalog.countries.end() && seat->owned && seat_id != unsigned(country)) {
						primary_seat = unsigned(country);
						if(data.catalog.humans.size() != data.catalog.countries.size()) data.catalog.humans.assign(data.catalog.countries.size(), 0);
						data.catalog.humans[seat_id] = 1;
						seat->diplomats -= data.catalog.ai_nation_diplomats;
						frontend.enter_campaign(seat_id);
					}
				}
				if(!data.catalog.startup_fired) preview_start_states(data.catalog); // the start screen's state view (EU4 has them from its setup)
				if(!data.catalog.startup_fired) preview_unassign_start_leaders(data.catalog, unsigned(country)); // EU4 assigns no leaders at load
				update_label();
			}
			break;
		case preview_ui_action::back:
			clock.pause(true);
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size())
				data.catalog.countries[player].diplomats += data.catalog.ai_nation_diplomats;
			frontend.exit_campaign();
			update_label();
			break;
		case preview_ui_action::inspect: frontend.toggle_inspector(); break;
		case preview_ui_action::diplomacy_category: if(target.argument) frontend.toggle_diplomacy_category(target.argument - 1); break;
		// A diplomatic action row (catalog.diplomatic_actions, one-based) sent to the viewed country; the answer shows as the
		// view's message (preview_player_diplomatic_action).
		case preview_ui_action::diplomatic_action:
			if(const auto player = frontend.playing_country(), to = frontend.diplomacy_country();
					player && to && target.argument && target.argument <= data.catalog.diplomatic_actions.size()) {
				auto const& action = data.catalog.diplomatic_actions[target.argument - 1];
				frontend.diplomacy_message = preview_player_diplomatic_action(data.catalog, unsigned(player), unsigned(to), action.key, map_size_texels());
				frontend.invalidate();
			}
			break;
		case preview_ui_action::assault:
			// eu4.exe's assault order (preview_order_assault): it pays the military power and cannot be called off.
			if(selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size()) {
				preview_order_assault(data.catalog, size_t(selected_army));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::protect_trade:
			if(selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size()) {
				auto& fleet = data.catalog.armies[size_t(selected_army)];
				if(fleet.navy && fleet.owner == frontend.playing_country()) {
					fleet.protect_trade = !fleet.protect_trade;
					preview_refresh_trade(data.catalog);
					frontend.invalidate();
				}
			}
			break;
		// The trade page's Send (countrytradeview.gui send_merchant) opens send_merchant_window for that node; its office and
		// transit buttons send or re-task the merchant (preview_merchant_command), Recall frees it. Nothing moves a merchant
		// from another node.
		case preview_ui_action::merchant:
			if(frontend.playing_country() && target.argument && target.argument < data.catalog.trade_outgoing.size()) {
				frontend.merchant_node = uint16_t(target.argument);
				frontend.merchant_message.clear();
				frontend.invalidate();
			}
			break;
		// A trade route branch's steer_button (trade map mode): the player's merchant goes to the link's source node to steer
		// trade down that link (preview_merchant_command). Refused, it opens the node's send_merchant_window with the reason.
		// Where the player's merchant already steers down it, nothing changes. The button's handler is not traced; this is
		// what the button offers in EU4.
		case preview_ui_action::steer_trade:
			if(const auto player = frontend.playing_country(); player && target.argument) {
				const auto node = uint16_t((target.argument - 1) / 64);
				const unsigned link = (target.argument - 1) % 64;
				if(node >= data.catalog.trade_outgoing.size() || link >= data.catalog.trade_outgoing[node].size()) break;
				auto const& placed = data.catalog.countries[player].merchants_placed;
				if(std::ranges::any_of(placed, [&](auto const& m) { return m.node == node && m.steer && m.direction == link; })) break;
				const auto refusal = preview_merchant_command(data.catalog, unsigned(player), node, true, link);
				if(refusal != preview_merchant_refusal::none) {
					frontend.merchant_node = node;
					frontend.merchant_message.assign(preview_merchant_refusal_text(refusal));
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::merchant_collect:
		case preview_ui_action::merchant_transfer:
			if(const auto player = frontend.playing_country(); player && frontend.merchant_node) {
				const bool transfer = target.action == preview_ui_action::merchant_transfer;
				if(transfer && !target.argument) break;
				const auto refusal = preview_merchant_command(data.catalog, unsigned(player), frontend.merchant_node, transfer, transfer ? target.argument - 1 : 0);
				frontend.merchant_message.assign(preview_merchant_refusal_text(refusal));
				if(refusal == preview_merchant_refusal::none) frontend.merchant_node = 0;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::merchant_recall:
			if(const auto player = frontend.playing_country(); player && frontend.merchant_node) {
				preview_merchant_recall(data.catalog, unsigned(player), frontend.merchant_node);
				frontend.merchant_node = 0;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::merchant_cancel:
			frontend.merchant_node = 0;
			frontend.invalidate();
			break;
		case preview_ui_action::peace_send:
			if(frontend.peace_target) {
				frontend.open_diplomacy(frontend.peace_target);
				activate_ui({preview_ui_action::declare_war, 0});
			}
			break;
		case preview_ui_action::peace_toggle:
			if(target.argument && target.argument <= frontend.peace_row_provinces.size()) {
				const auto p = frontend.peace_row_provinces[target.argument - 1];
				if(const auto found = std::ranges::find(frontend.peace_selected, p); found != frontend.peace_selected.end()) frontend.peace_selected.erase(found);
				else frontend.peace_selected.push_back(p);
				refresh_peace_map(true);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::peace_gold_more:
			frontend.peace_gold_steps = std::min(5u, frontend.peace_gold_steps + 1);
			frontend.invalidate();
			break;
		case preview_ui_action::peace_gold_less:
			if(frontend.peace_gold_steps) --frontend.peace_gold_steps;
			frontend.invalidate();
			break;
		case preview_ui_action::take_loan:
			if(const auto player = frontend.playing_country(); player) { preview_take_loan(data.catalog, player); frontend.invalidate(); }
			break;
		case preview_ui_action::repay_loan:
		case preview_ui_action::repay_all_loans:
			if(const auto player = frontend.playing_country(); player) {
				auto& m = data.catalog.countries[player].military;
				while(!m.loans.empty() && m.treasury >= m.loans.front().amount) {
					m.treasury -= m.loans.front().amount;
					m.loans.erase(m.loans.begin());
					if(target.action == preview_ui_action::repay_loan) break;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::peace_clear:
			frontend.peace_gold_steps = 0;
			frontend.peace_selected.clear();
			refresh_peace_map(true);
			frontend.invalidate();
			break;
		case preview_ui_action::peace_suggest:
			frontend.peace_suggest_pending = true;
			frontend.invalidate();
			break;
		case preview_ui_action::advisor_hire:
			// Hire an advisor from the player's pool (argument: row + 1); it takes its category's seat.
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				if(auto& nation = data.catalog.countries[player]; size_t(target.argument - 1) < nation.advisor_pool.size()) {
					const double price = preview_hire_price(data.catalog, nation, nation.advisor_pool[target.argument - 1], preview_calendar_year(data.catalog));
					if(price <= nation.military.treasury) preview_hire_advisor(data.catalog, nation, target.argument - 1, preview_day(state.current_date.value), price);
				}
				preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::advisor_fire:
			if(const auto player = frontend.playing_country(); player && target.argument >= 1 && target.argument <= 3) {
				preview_fire_advisor(data.catalog, data.catalog.countries[player], target.argument - 1);
				preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::take_decision:
			// The decisions page's execute button (preview_player_take_decision), for the player's own country only.
			if(const auto player = frontend.playing_country(); player && target.argument) {
				if(preview_player_take_decision(data.catalog, unsigned(player), target.argument - 1, preview_day(data.catalog.today), frontend.event_year)) {
					dirty_label_countries.assign(data.catalog.countries.size(), true);
					apply_ownership_views(); // a formed nation's colour (apply_color_changes)
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::set_focus:
			// The court's national focus buttons: the current focus removes it, another sets it (cooldown preview_focus_wait_days).
			if(const auto player = frontend.playing_country(); player && target.argument >= 0 && target.argument <= 2) {
				auto& nation = data.catalog.countries[player];
				if(nation.military.focus == int(target.argument)) {
					if(!preview_focus_wait_days(data.catalog, nation)) {
						nation.military.focus = -1;
						nation.focus_changed = data.catalog.start_days + int(data.catalog.today);
					}
				} else preview_set_focus(data.catalog, nation, int(target.argument));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::advisor_promote:
			// The court's promote button (preview_promote_advisor): +1 skill for 60 months of salary.
			if(const auto player = frontend.playing_country(); player && target.argument >= 1 && target.argument <= 3) {
				if(preview_promote_advisor(data.catalog, data.catalog.countries[player], target.argument - 1, preview_calendar_year(data.catalog))) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::build_open:
			// A building slot of the player's own province: open the build list (eu4_preview_buildings.hpp).
			if(const auto player = frontend.playing_country(); player && selected && selected < data.catalog.owners.size() && data.catalog.owners[selected] == player) {
				frontend.build_open = true;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::build_choose:
			if(const auto player = frontend.playing_country(); player && selected && target.argument >= 1 && target.argument <= frontend.build_rows.size()) {
				preview_start_building(data.catalog, selected, unsigned(player), frontend.build_rows[target.argument - 1]);
				frontend.build_open = false;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::build_close:
			frontend.build_open = false;
			frontend.invalidate();
			break;
		case preview_ui_action::reform_open:
			// EU4's reform view, in the country window's government page.
			if(frontend.playing_country()) {
				frontend.open_management(preview_management_page::government);
				frontend.reform_open = true;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::reform_choose:
			// Enact a reform of the next level (preview_enact_reform: its trigger must hold and the progress cover the cost).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1 && target.argument <= frontend.reform_rows.size()) {
				if(preview_enact_reform(data.catalog, unsigned(player), frontend.reform_rows[target.argument - 1].first, preview_calendar_year(data.catalog))) {
					preview_aggregate_economy(data.catalog); // the view stays open, as in EU4
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::make_state:
		case preview_ui_action::abandon_state:
			// The state view's make_state / abandon_state buttons (eu4_preview_cores.hpp).
			if(const auto player = frontend.playing_country(); player && selected) {
				const bool changed = target.action == preview_ui_action::make_state ? preview_make_state(data.catalog, unsigned(player), uint16_t(selected)) :
					preview_abandon_state(data.catalog, unsigned(player), uint16_t(selected));
				if(changed) preview_apply_governing_capacity(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::send_missionary:
			// The province view's religion button (EU4's religion_button): send a missionary (preview_send_missionary).
			if(const auto player = frontend.playing_country(); player && selected) {
				preview_send_missionary(data.catalog, unsigned(player), uint16_t(selected));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::religion_send:
			// The religion view's per-province SEND button: the row's province (frontend.owned_cache).
			if(const auto player = frontend.playing_country(); player && frontend.owned_row_province(size_t(target.argument))) {
				preview_send_missionary(data.catalog, unsigned(player), frontend.owned_row_province(size_t(target.argument)));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::change_autonomy:
			// The province view's decrease (0) / increase (1) autonomy buttons.
			if(const auto player = frontend.playing_country(); player && selected) {
				if(preview_change_autonomy(data.catalog, unsigned(player), uint16_t(selected), target.argument == 1, preview_day(state.current_date.value)))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::maintenance:
			// The economy view's army (0 down, 1 up) and navy (2 down, 3 up) maintenance buttons, 10% a step.
			if(const auto player = frontend.playing_country(); player) {
				auto& c = data.catalog.countries[player];
				auto& slider = target.argument < 2 ? c.land_maintenance : c.naval_maintenance;
				slider = std::clamp(std::round((slider + (target.argument % 2 ? .1 : -.1)) * 10.0) / 10.0, 0.0, 1.0);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::root_out:
			// The economy view's root out corruption buttons: -10% (0) / +10% (1) of the slider.
			if(const auto player = frontend.playing_country(); player) {
				auto& slider = data.catalog.countries[player].root_out_slider;
				slider = std::clamp(std::round((slider + (target.argument == 1 ? .1 : -.1)) * 10.0) / 10.0, 0.0, 1.0);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::state_sort:
			// The area view's sort headers: the same column again flips the direction.
			if(target.argument == frontend.state_sort_column) frontend.state_sort_descending = !frontend.state_sort_descending;
			else { frontend.state_sort_column = target.argument; frontend.state_sort_descending = false; }
			frontend.invalidate();
			break;
		case preview_ui_action::diplomacy_tab:
			// The diplomacy view's sub-tabs: 0 actions, 1 opinions, 2 feedback.
			frontend.select_diplomacy_tab(target.argument);
			break;
		case preview_ui_action::diplomacy_sort:
			// The diplomacy view's opinion list headers: the same header again flips the direction.
			if(target.argument == frontend.diplomacy_sort_column) frontend.diplomacy_sort_descending = !frontend.diplomacy_sort_descending;
			else { frontend.diplomacy_sort_column = target.argument; frontend.diplomacy_sort_descending = false; }
			frontend.invalidate();
			break;
		case preview_ui_action::area_view:
			// The province view's tabs: 0 the province, 1 its area (EU4's state view).
			frontend.area_view_open = target.argument == 1;
			frontend.invalidate();
			break;
		case preview_ui_action::invest:
			// A trade company investment in the inspected province's area (preview_make_investment).
			if(const auto player = frontend.playing_country(); player && selected && target.argument >= 1 && target.argument <= frontend.investment_slots.size() &&
					selected < data.catalog.province_profiles.size()) {
				if(preview_make_investment(data.catalog, unsigned(player), data.catalog.province_profiles[selected].area_key, frontend.investment_slots[target.argument - 1],
						preview_calendar_year(data.catalog), preview_day(data.catalog.today)))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::reform_close:
			frontend.reform_open = false;
			frontend.invalidate();
			break;
		case preview_ui_action::idea_slot:
			// An idea-group slot: buy the next idea of a chosen group, or open the group list for the next free slot.
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				auto const& nation = data.catalog.countries[player];
				const size_t slot = target.argument - 1;
				if(slot < nation.idea_choices.size()) {
					if(preview_buy_idea(data.catalog, unsigned(player), slot)) preview_aggregate_economy(data.catalog);
				} else if(slot == nation.idea_choices.size() && slot < preview_idea_slots(data.catalog, nation)) frontend.idea_select_open = true;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::building_demolish:
			// A building slot's demolish button (preview_demolish_building): slot k holds the province's k-th building.
			if(const auto player = frontend.playing_country(); player && selected && target.argument >= 1) {
				if(preview_demolish_building(data.catalog, unsigned(player), uint16_t(selected), target.argument - 1)) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::great_project_upgrade:
		case preview_ui_action::great_project_cancel:
		case preview_ui_action::great_project_boost:
			// A great project row's build_upgrade_button (preview_start_great_project_upgrade), use_money_to_boost_button
			// (argument: the row) or use_manpower_to_boost_button (the row + 100); shift repeats a boost up to 5 times
			// (FUN_14026b8e0). Rows count the province's projects from 1.
			if(const auto player = frontend.playing_country(); player && selected && selected < data.catalog.province_profiles.size()) {
				auto const& projects = data.catalog.province_profiles[selected].great_projects;
				const bool manpower = target.argument > 100;
				const size_t row = size_t(target.argument % 100);
				if(row >= 1 && row <= projects.size()) {
					const std::string key = projects[row - 1].first;
					if(target.action == preview_ui_action::great_project_cancel) preview_cancel_great_project_upgrade(data.catalog, unsigned(player), uint16_t(selected), key);
					else if(target.action == preview_ui_action::great_project_upgrade) preview_start_great_project_upgrade(data.catalog, unsigned(player), uint16_t(selected), key);
					else preview_boost_great_project(data.catalog, unsigned(player), uint16_t(selected), key, manpower, GetKeyState(VK_SHIFT) < 0 ? 5 : 1);
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::idea_abandon:
			// EU4's abandon_idea_button on a chosen group (preview_abandon_idea_group).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				if(preview_abandon_idea_group(data.catalog, unsigned(player), target.argument - 1)) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::idea_choose:
			// The argument is the group's catalog index + 1 (repeat_id of the idea_groups_* lists).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				preview_choose_idea_group(data.catalog, unsigned(player), target.argument - 1, frontend.event_year);
				frontend.idea_select_open = false;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::idea_select_close:
			frontend.idea_select_open = false;
			frontend.invalidate();
			break;
		case preview_ui_action::buy_development:
			// One point of base tax (argument 1), production (2) or manpower (3) in the selected province.
			if(const auto player = frontend.playing_country(); player && selected && target.argument >= 1 && target.argument <= 3) {
				if(preview_buy_development(data.catalog, selected, unsigned(player), target.argument - 1)) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::add_trade_company:
			if(const auto player = frontend.playing_country(); player && selected && preview_add_trade_company(data.catalog, unsigned(player), uint16_t(selected))) {
				preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::make_core:
			// Start making the selected province a core (eu4_preview_cores.hpp).
			if(const auto player = frontend.playing_country(); player && selected) {
				preview_start_core(data.catalog, selected, unsigned(player));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::embrace_institution:
			// Embrace an institution from the technology page (argument 1-8, common/institutions order).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				const size_t k = target.argument - 1;
				if(preview_can_embrace(data.catalog, unsigned(player), k)) {
					preview_embrace_institution(data.catalog, unsigned(player), k, &event_dice);
					preview_aggregate_economy(data.catalog);
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::research_tech:
			// Research the next level of a tree (argument 1 adm, 2 dip, 3 mil) with monarch power (eu4_preview_technology.hpp).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1 && target.argument <= 3) {
				if(preview_research_technology(data.catalog, unsigned(player), target.argument - 1, frontend.event_year))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::message_popup_ok:
			// DefaultPopup's OK (CenterOK): the campaign country's oldest waiting message is closed.
			if(const auto seat = frontend.playing_country()) {
				auto& waiting = data.catalog.message_popups;
				if(const auto at = std::ranges::find(waiting, unsigned(seat), &preview_catalog::log_message::country); at != waiting.end()) waiting.erase(at);
				frontend.message_settings_type.clear();
				frontend.invalidate();
			}
			break;
		case preview_ui_action::message_settings_open:
			// The popup's Settings button: messagesettings.gui for the shown message's type, with its current settings.
			if(const auto seat = frontend.playing_country()) {
				auto const& waiting = data.catalog.message_popups;
				if(const auto at = std::ranges::find(waiting, unsigned(seat), &preview_catalog::log_message::country); at != waiting.end()) {
					const auto found = data.catalog.message_types.find(at->type);
					if(found != data.catalog.message_types.end()) {
						auto const& t = found->second;
						frontend.message_settings_type = at->type;
						frontend.message_settings_edit = {t.log, t.popup, t.onmap, t.pause, t.map_icon};
					}
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::message_settings_toggle:
			if(target.argument >= 1 && target.argument <= 5) frontend.message_settings_edit[target.argument - 1] = !frontend.message_settings_edit[target.argument - 1];
			frontend.invalidate();
			break;
		case preview_ui_action::message_settings_ok:
			// OK applies the edits to the type (log and popup take effect for later messages); Cancel drops them.
			if(const auto found = data.catalog.message_types.find(frontend.message_settings_type); found != data.catalog.message_types.end()) {
				auto& t = found->second;
				const auto& e = frontend.message_settings_edit;
				t.log = e[0]; t.popup = e[1]; t.onmap = e[2]; t.pause = e[3]; t.map_icon = e[4];
				// Kept in mercator_settings.txt for later sessions.
				graphics.messages[frontend.message_settings_type] = e;
				preview_write_graphics_settings(graphics_settings_path, graphics);
			}
			frontend.message_settings_type.clear();
			frontend.invalidate();
			break;
		case preview_ui_action::message_settings_cancel:
			frontend.message_settings_type.clear();
			frontend.invalidate();
			break;
		case preview_ui_action::alert: {
			// Left-clicking an alert (FUN_140e01070, the alert window's click handler, switch on the alert id). Most open the
			// country view at a tab (FUN_140820990(topbar, tab): 0 economy, 1 technology, 2 court, 3 government,
			// 4 diplomacy, 6 religion, 7 missions, 8 decisions, 9 ideas, 10 stability, 11 military, 12 subjects,
			// 13 estates); the rest have their own windows.
			using page = preview_management_page;
			const unsigned id = target.argument;
			std::optional<page> tab;
			switch(id) {
			case 0: case 1: case 5: case 0x18: case 0x1b: case 0x40: case 0x41: tab = page::economy; break;
			case 0x11: case 0x17: case 0x48: tab = page::technology; break;
			case 4: case 0x2c: case 0x2e: case 0x5e: tab = page::court; break;
			case 0x33: case 0x68: case 0x3c: case 0x56: case 0x59: case 0x52: tab = page::government; break;
			case 0x24: tab = page::diplomacy; break;
			case 0x10: case 0x23: case 0x2b: case 0x2d: case 0x36: case 0x49: case 0x50: case 0x58: case 0x69: case 0x70: tab = page::religion; break;
			case 0x16: tab = page::missions; break;
			case 0xd: case 0x55: tab = page::decisions; break;
			case 3: case 0x1a: tab = page::ideas; break;
			case 0xc: case 0xe: case 0x13: case 0x1c: case 0x1f: case 0x2f: case 0x3a: case 0x1e: case 0x38: tab = page::stability; break;
			case 0x12: case 0x20: case 0x6a: case 0x51: tab = page::military; break;
			case 0x29: tab = page::subjects; break;
			case 0x3b: case 0x3f: case 0x5a: case 0x6c: case 0x6d: case 0x6e: case 0x6f: tab = page::estates; break;
			default: break;
			}
			if(tab) { frontend.open_management(*tab); break; }
			const unsigned player = frontend.playing_country();
			if(!player) break;
			if(id == 0x2a) frontend.open_diplomacy(player); // too few rivals: the diplomacy view of the player's own country
			else if(id == 0xf) { // FUN_140e007b0: the diplomacy view of the next listed country, cycling
				const auto list = preview_disputed_successions(data.catalog, player);
				if(!list.empty()) frontend.open_diplomacy(list[alert_cycle[id]++ % list.size()]);
			} else if(id == 6) {
				// FUN_140e00160 opens the war view of the player's war; Mercator has no war view yet, so the diplomacy view of
				// the first enemy stands in for it.
				for(auto const& w : data.catalog.wars) {
					const bool attacker = std::ranges::find(w.attackers, player) != w.attackers.end();
					if(!attacker && std::ranges::find(w.defenders, player) == w.defenders.end()) continue;
					auto const& enemies = attacker ? w.defenders : w.attackers;
					if(!enemies.empty()) { frontend.open_diplomacy(enemies.front()); break; }
				}
			} else if(id == 0x5d) {
				// FUN_140831790 opens the trade node window of the next node with idle trade power; Mercator has no node
				// window, so the trade map mode stands in for it.
				select_map_mode(preview_map_mode::trade);
			}
			break;
		}
		case preview_ui_action::great_powers_open:
			frontend.great_powers_open = !frontend.great_powers_open;
			frontend.invalidate();
			break;
		case preview_ui_action::great_powers_close:
			frontend.great_powers_open = false;
			frontend.invalidate();
			break;
		case preview_ui_action::message_popup_goto:
			// DefaultPopup's DeclineButton ("Go to", <TYPE>_BTN3): closes the message and centres the map on its province.
			if(const auto seat = frontend.playing_country()) {
				auto& waiting = data.catalog.message_popups;
				if(const auto at = std::ranges::find(waiting, unsigned(seat), &preview_catalog::log_message::country); at != waiting.end()) {
					const auto province = at->province;
					waiting.erase(at);
					auto const& centroids = data.catalog.province_centroids;
					auto const& raster = state.map_state.map_data;
					if(province < centroids.size() && centroids[province].x >= 0.f && raster.size_x && raster.size_y)
						state.map_state.pos = centroids[province] / glm::vec2{float(raster.size_x), float(raster.size_y)};
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::colonial_ok:
			// NewColonialCountryPopup's OK: the typed name (the suggested one when left as it was) is the nation's.
			if(const auto nation = frontend.colonial_popup_nation; nation && nation < data.catalog.countries.size()) {
				auto name = frontend.colonial_name_edit;
				while(!name.empty() && name.back() == L' ') name.pop_back();
				while(!name.empty() && name.front() == L' ') name.erase(name.begin());
				if(!name.empty()) {
					auto& k = data.catalog.countries[nation];
					k.name = k.label = k.adjective = name;
				}
				std::erase(data.catalog.new_colonial_popups, nation);
				dirty_label_countries.assign(data.catalog.countries.size(), true);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::colonial_type:
			// A subject_types checkbox: the new colonial nation's subject type (preview_change_colonial_type).
			if(const auto nation = frontend.colonial_popup_nation; nation && target.argument >= 1 &&
					size_t(target.argument) <= data.catalog.colonial_subject_types.size()) {
				if(preview_change_colonial_type(data.catalog, nation, data.catalog.colonial_subject_types[size_t(target.argument) - 1]))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::event_choose:
			// The player's choice in the event window: the event's immediate block and the chosen option run now. A
			// secondary seat answers its seat event (preview_answer_seat_event checks the option is offered).
			if(const auto seat = frontend.playing_country(); seat && frontend.event_seat_index != SIZE_MAX && target.argument &&
					target.argument <= frontend.event_option_indices.size()) {
				if(preview_answer_seat_event(data.catalog, unsigned(seat), frontend.event_seat_index,
						frontend.event_option_indices[target.argument - 1], frontend.event_year))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
				break;
			}
			if(const auto player = frontend.playing_country(); player && target.argument && target.argument <= frontend.event_option_indices.size() &&
					!data.catalog.pending_events.empty()) {
				const auto due = std::ranges::find_if(data.catalog.pending_events, [&](auto const& p) { return p.day <= data.catalog.today; });
				if(due == data.catalog.pending_events.end()) break;
				const auto pending = *due;
				data.catalog.pending_events.erase(due);
				if(const auto* e = preview_find_event(data.catalog, pending.id)) {
					preview_apply_event_option(data.catalog, unsigned(player), *e, frontend.event_option_indices[target.argument - 1],
						preview_day(state.current_date.value), frontend.event_year, pending.from, pending.province);
					preview_aggregate_economy(data.catalog);
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::peace_close:
			frontend.peace_target = 0;
			refresh_peace_map();
			frontend.invalidate();
			break;
		case preview_ui_action::policy_slot:
			// A policy slot on the decisions page (argument: category x 10 + slot, one-based slot): an active policy is
			// repealed (preview_repeal_policy, when its lock is over), a free or empty slot opens the policy picker.
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				const unsigned kind = target.argument / 10, slot = target.argument % 10;
				auto const& nation = data.catalog.countries[player];
				std::vector<uint16_t> active;
				for(auto const& a : nation.active_policies) if(a.category == kind) active.push_back(a.policy);
				if(slot >= 1 && slot <= active.size()) preview_repeal_policy(data.catalog, unsigned(player), active[slot - 1], frontend.event_year);
				else if(kind < 3) frontend.policy_select_category = int(kind);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::policy_choose:
			// A policy in the picker (argument: its index in catalog.policies + 1): enacted when preview_policy_refusal allows it.
			if(const auto player = frontend.playing_country(); player && target.argument >= 1) {
				if(preview_enact_policy(data.catalog, unsigned(player), target.argument - 1, frontend.event_year)) frontend.policy_select_category = -1;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::policy_close:
			frontend.policy_select_category = -1;
			frontend.invalidate();
			break;
		case preview_ui_action::army_goto:
			// The troop panel's Go to: the camera centres on the army's province (its centroid), zoom kept.
			if(selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size()) {
				const auto at = data.catalog.armies[size_t(selected_army)].location;
				auto const& centroids = data.catalog.province_centroids;
				auto const& raster = state.map_state.map_data;
				if(at < centroids.size() && centroids[at].x >= 0.f && raster.size_x && raster.size_y)
					state.map_state.pos = centroids[at] / glm::vec2{float(raster.size_x), float(raster.size_y)};
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_next:
		case preview_ui_action::army_prev:
			// The troop panel's next / previous: the player's next army (or fleet, as the one shown) in Mercator's army order,
			// wrapping around; the camera follows it.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size()) {
				auto const& armies = data.catalog.armies;
				const bool navy = armies[size_t(selected_army)].navy;
				const int n = int(armies.size()), step = target.action == preview_ui_action::army_next ? 1 : n - 1;
				for(int i = (selected_army + step) % n; i != selected_army; i = (i + step) % n) {
					auto const& a = armies[size_t(i)];
					if(a.owner != unsigned(player) || a.navy != navy || a.units.empty()) continue;
					selected_army = i;
					selected_armies = {i};
					frontend.selected_army = i;
					frontend.selected_count = 1;
					activate_ui({preview_ui_action::army_goto});
					break;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_disband:
			// The troop panel's disband button (preview_disband_army): the player's own army, when eu4.exe's check allows it.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				if(preview_disband_army(data.catalog, size_t(selected_army))) {
					selected_army = -1;
					selected_armies.clear();
					frontend.selected_army = -1;
					frontend.selected_count = 0;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::recruit_general:
			// The military view's Recruit General button (preview_recruit_general): a new general joins the leaders.
			if(const auto player = frontend.playing_country(); player) {
				preview_recruit_general(data.catalog, unsigned(player));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::culture_select:
			// The government view's select button on an accepted culture's row: make it the primary culture.
			if(const auto player = frontend.playing_country(); player) {
				const auto key = frontend.culture_row_key(0, size_t(target.argument));
				if(!key.empty() && preview_set_primary_culture(data.catalog, unsigned(player), key)) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::culture_promote:
		case preview_ui_action::culture_demote:
			// The government view's promote (other cultures' rows) / demote (accepted rows) buttons; the argument is the row.
			if(const auto player = frontend.playing_country(); player) {
				const bool promote = target.action == preview_ui_action::culture_promote;
				const auto key = frontend.culture_row_key(promote ? 1 : 0, size_t(target.argument));
				if(!key.empty() && (promote ? preview_promote_culture(data.catalog, unsigned(player), key) : preview_demote_culture(data.catalog, unsigned(player), key)))
					preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::recruit_leader:
			// The military view's Recruit Admiral (1) / Conquistador (2) / Explorer (3) buttons (preview_recruit_leader).
			if(const auto player = frontend.playing_country(); player && target.argument >= 1 && target.argument <= 3) {
				preview_recruit_leader(data.catalog, unsigned(player), preview_leader_kind(target.argument));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::leader_open:
			// The army card's leader button opens the leader picker for the selected army of the player's; again closes it.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player))
				frontend.leader_select_army = frontend.leader_select_army == selected_army ? -1 : selected_army;
			frontend.invalidate();
			break;
		case preview_ui_action::leader_choose:
			// A picker row: the leader takes command (preview_assign_leader) and the picker closes, as EU4's does.
			if(target.argument && frontend.leader_select_army >= 0 &&
					preview_assign_leader(data.catalog, size_t(frontend.leader_select_army), int(target.argument) - 1))
				frontend.leader_select_army = -1;
			frontend.invalidate();
			break;
		case preview_ui_action::leader_none:
			if(frontend.leader_select_army >= 0 && preview_remove_leader(data.catalog, size_t(frontend.leader_select_army)))
				frontend.leader_select_army = -1;
			frontend.invalidate();
			break;
		case preview_ui_action::leader_dismiss:
		case preview_ui_action::leader_detach:
			// The military view's leader row buttons; the argument is the registry index, one-based.
			if(const auto player = frontend.playing_country(); player && target.argument) {
				if(target.action == preview_ui_action::leader_dismiss) preview_dismiss_leader(data.catalog, unsigned(player), target.argument - 1);
				else preview_detach_leader(data.catalog, unsigned(player), target.argument - 1);
			}
			frontend.invalidate();
			break;
		case preview_ui_action::leader_close:
			frontend.leader_select_army = -1;
			frontend.invalidate();
			break;
		case preview_ui_action::reorg_open:
			// Argument 0: the unit panel's button (the selected unit and a new one); 1: the selection bar's (the first two
			// selected units, under the merge check).
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				if(target.argument == 1) {
					if(selected_armies.size() < 2 || !preview_merge_refusal(data.catalog, {selected_armies[0], selected_armies[1]}).empty()) break;
					frontend.reorg_left = selected_armies[0];
					frontend.reorg_right = selected_armies[1];
				} else {
					frontend.reorg_left = selected_army;
					frontend.reorg_right = -1;
				}
				frontend.reorg_open = true;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::reorg_close:
			frontend.reorg_open = false;
			frontend.invalidate();
			break;
		case preview_ui_action::reorg_move:
		case preview_ui_action::reorg_kind:
			// One regiment (its row, the right list's from 1001) or a whole kind (1-4 to the right, 11-14 to the left).
			if(const auto player = frontend.playing_country(); player && frontend.reorg_open && frontend.reorg_left >= 0 &&
					size_t(frontend.reorg_left) < data.catalog.armies.size() && data.catalog.armies[size_t(frontend.reorg_left)].owner == unsigned(player)) {
				const bool leftward = target.action == preview_ui_action::reorg_move ? target.argument > 1000 : target.argument > 10;
				const size_t left = size_t(frontend.reorg_left);
				const size_t right = frontend.reorg_right >= 0 ? size_t(frontend.reorg_right) : SIZE_MAX;
				if(leftward && right == SIZE_MAX) break;
				const size_t from = leftward ? right : left;
				std::vector<size_t> rows;
				if(target.action == preview_ui_action::reorg_move) {
					if(const unsigned row = leftward ? target.argument - 1001 : target.argument - 1; target.argument >= 1) rows.push_back(row);
				} else {
					static constexpr std::array<std::string_view, 4> land{"infantry", "cavalry", "artillery", ""}, naval{"heavy_ship", "light_ship", "galley", "transport"};
					const unsigned k = (leftward ? target.argument - 11 : target.argument - 1);
					if(k < 4) rows = preview_regiments_of_kind(data.catalog, from, (data.catalog.armies[left].navy ? naval : land)[k]);
				}
				const size_t to = leftward ? left : right;
				if(const auto went = preview_reorg_transfer(data.catalog, from, to, rows); went != SIZE_MAX && !leftward) frontend.reorg_right = int(went);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::reorg_select:
			// The select-this-unit buttons: the side becomes the selection and the window closes.
			if(const int pick = target.argument == 2 ? frontend.reorg_right : frontend.reorg_left; frontend.reorg_open && pick >= 0 &&
					size_t(pick) < data.catalog.armies.size() && !data.catalog.armies[size_t(pick)].units.empty()) {
				selected_army = pick;
				selected_armies.assign(1, pick);
				frontend.selected_army = pick;
				frontend.selected_count = 1;
				frontend.selected_list = selected_armies;
				frontend.reorg_open = false;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::siege_view_close:
			// The siege view's close button: hides the view, the army stays selected.
			frontend.siege_closed_army = frontend.selected_army;
			frontend.invalidate();
			break;
		case preview_ui_action::siege_view_toggle:
			// The army panel's goto_siege_button: shows the closed siege view again, or closes it.
			frontend.siege_closed_army = frontend.siege_closed_army == frontend.selected_army ? -1 : frontend.selected_army;
			frontend.invalidate();
			break;
		case preview_ui_action::mothball_all_forts:
		case preview_ui_action::activate_all_forts:
			// The military view's mothball_all / activate_all buttons.
			if(const auto player = frontend.playing_country(); player) {
				preview_set_all_forts_mothballed(data.catalog, unsigned(player), target.action == preview_ui_action::mothball_all_forts);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::go_bankrupt:
			// The economy view's declare bankruptcy button (FUN_14033b600, then GoBankrupt).
			if(const auto player = frontend.playing_country(); player && preview_bankruptcy_check(data.catalog, unsigned(player)) == "VOLUNTEER_BANKRUPT") {
				preview_go_bankrupt(data.catalog, unsigned(player));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::debase_currency:
			// The economy view's debase currency button: one charge, the most possible with Shift (FUN_1405d4900).
			if(const auto player = frontend.playing_country(); player) {
				preview_debase_currency(data.catalog, unsigned(player), GetKeyState(VK_SHIFT) < 0 ? INT_MAX : 1);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::war_taxes:
			// The economy view's raise / stop war taxes button.
			if(const auto player = frontend.playing_country(); player) {
				preview_set_war_taxes(data.catalog, unsigned(player), !data.catalog.countries[player].war_taxes);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::monarch_general:
			// The military view's make-ruler (1) / make-heir (2) general buttons.
			if(const auto player = frontend.playing_country(); player && (target.argument == 1 || target.argument == 2)) {
				preview_convert_monarch_to_general(data.catalog, unsigned(player), target.argument == 2);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_detach_damaged:
			// The unit card's detach damaged: the new unit (when one was made) becomes the selection, as after a split.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				if(const auto made = preview_detach_damaged(data.catalog, size_t(selected_army)); made != SIZE_MAX) {
					selected_army = int(made);
					selected_armies.assign(1, int(made));
					frontend.selected_army = int(made);
					frontend.selected_count = 1;
					frontend.selected_list = selected_armies;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_merge:
			// The selection bar's merge: the kept unit becomes the selection.
			if(const auto player = frontend.playing_country(); player && selected_armies.size() >= 2 && std::ranges::all_of(selected_armies, [&](int u) {
					return u >= 0 && size_t(u) < data.catalog.armies.size() && data.catalog.armies[size_t(u)].owner == unsigned(player); })) {
				play_unit_sound("mergearmynavy"); // the merge button's handler plays it before its command (FUN_141470b20)
				if(const auto kept = preview_merge_armies(data.catalog, selected_armies); kept != SIZE_MAX) {
					selected_army = int(kept);
					selected_armies.assign(1, int(kept));
					frontend.selected_army = int(kept);
					frontend.selected_count = 1;
					frontend.selected_list = selected_armies;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_attach:
		case preview_ui_action::army_allow_attach:
			// The unit panel's attach (follow the first unit that qualifies, or let go) and allow-attach toggle.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				if(target.action == preview_ui_action::army_attach) preview_toggle_attach(data.catalog, size_t(selected_army));
				else data.catalog.armies[size_t(selected_army)].allow_attach = !data.catalog.armies[size_t(selected_army)].allow_attach;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_scorch:
			// The troop panel's scorch button (preview_scorch_earth); the modifier's other terms are applied as an event's.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				const auto province = data.catalog.armies[size_t(selected_army)].location;
				if(preview_scorch_earth(data.catalog, size_t(selected_army), preview_day(state.current_date.value)))
					if(const auto found = data.catalog.named_modifiers.find("scorched_earth"); found != data.catalog.named_modifiers.end())
						preview_apply_province_modifiers(data.catalog, province, found->second, 1.0);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_consolidate:
			// The troop panel's consolidate regiments button (preview_consolidate).
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				preview_consolidate(data.catalog, size_t(selected_army));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_force_march:
			// The troop panel's forced march toggle (preview_toggle_force_march).
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				preview_toggle_force_march(data.catalog, size_t(selected_army));
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_detach_siege:
			// The troop panel's detach-for-siege button (preview_detach_siege): the detachment becomes the selection.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				if(const auto part = preview_detach_siege(data.catalog, size_t(selected_army)); part != SIZE_MAX) {
					selected_army = int(part);
					selected_armies.assign(1, int(part));
					frontend.selected_army = int(part);
					frontend.selected_count = 1;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_split:
			// The troop panel's split-in-half button (preview_split_army): the new half becomes the selection, as in EU4's
			// army panel after a split.
			if(const auto player = frontend.playing_country(); player && selected_army >= 0 && size_t(selected_army) < data.catalog.armies.size() &&
					data.catalog.armies[size_t(selected_army)].owner == unsigned(player)) {
				play_unit_sound("split_army_fleet"); // the split button's handler plays it before its command (FUN_14146a200)
				if(const auto half = preview_split_army(data.catalog, size_t(selected_army)); half != SIZE_MAX) {
					selected_army = int(half);
					selected_armies.assign(1, int(half));
					frontend.selected_army = int(half);
					frontend.selected_count = 1;
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::send_colonist:
			// The province view's colonist button (colonisationpanel.gui send_colonist_button): preview_send_colonist.
			if(const auto player = frontend.playing_country(); player && selected > 0)
				if(preview_send_colonist(data.catalog, unsigned(player), uint16_t(selected), map_size_texels())) frontend.invalidate();
			break;
		case preview_ui_action::complete_mission:
			// The mission view's complete button (countrymissionsview.gui mission_entry_button): the argument is the row x 8
			// plus the slot. Completes the player's mission when preview_mission_ready holds.
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size() && target.argument % 8u) {
				auto const& missions = data.catalog.countries[player].missions;
				const unsigned row = target.argument / 8u + 1u, slot = target.argument % 8u;
				for(size_t i = 0; i < missions.size(); ++i)
					if(missions[i].row == row && missions[i].slot == slot) {
						if(preview_mission_ready(data.catalog, unsigned(player), i, frontend.event_year)) {
							preview_complete_mission(data.catalog, unsigned(player), i, preview_day(data.catalog.today), frontend.event_year);
							preview_aggregate_economy(data.catalog);
							dirty_label_countries.assign(data.catalog.countries.size(), true);
						}
						break;
					}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::upgrade_rank:
			// The government view's rank button (FUN_1403167b0, executor FUN_1402bac00).
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size()) {
				if(preview_upgrade_rank(data.catalog, unsigned(player))) preview_aggregate_economy(data.catalog);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::strengthen_government:
			// The government view's Strengthen Government button (FUN_1403f78e0, executor FUN_1403f8520).
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size()) {
				preview_strengthen_government(data.catalog, data.catalog.countries[player]);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::promote_mercantilism:
			// The trade view's Promote Mercantilism button (FUN_1403f47a0, executor case 0x1a).
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size()) {
				preview_promote_mercantilism(data.catalog, data.catalog.countries[player]);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::reduce_war_exhaustion:
			// The stability page's Reduce button (preview_reduce_war_exhaustion).
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size()) {
				preview_reduce_war_exhaustion(data.catalog, data.catalog.countries[player]);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::boost_stability:
			if(const auto player = frontend.playing_country(); player && player < data.catalog.countries.size()) {
				auto& nation = data.catalog.countries[player];
				const double cost = preview_stability_cost(data.catalog.defines, nation);
				if(nation.stability < 3.0 && nation.military.power[0] >= cost &&
					preview_scripted_function(data.catalog, "can_increase_stability", preview_trigger_scope{&data.catalog, unsigned(player), preview_calendar_year(data.catalog)})) {
					nation.military.power[0] -= cost;
					preview_set_stability(data.catalog, unsigned(player), nation.stability + 1.0);
					preview_absolutism_action(data.catalog, unsigned(player), "stability");
				}
				frontend.invalidate();
			}
			break;
		case preview_ui_action::war_icon:
			// A war icon (argument: the enemy war leader): EU4's left click opens the War Overview (WAR_PROGRESS_ICON_D), a
			// second click on the same war closes it.
			if(const auto enemy = target.argument; enemy && enemy < data.catalog.countries.size() && frontend.playing_country()) {
				frontend.war_overview_enemy = frontend.war_overview_enemy == enemy ? 0u : enemy;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::declare_war_cb:
			// A casus belli row (argument: its place, one-based) or No Casus Belli (0).
			if(target.argument <= frontend.declare_war_cbs.size()) {
				frontend.declare_war_cb = target.argument ? frontend.declare_war_cbs[target.argument - 1] : std::string{};
				frontend.declare_war_cb_set = true;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::declare_war_confirm:
			// The dialog's Declare War: the war with the picked casus belli, else fallback_wargoal and -2 stability.
			if(const auto player = frontend.playing_country(), target_country = frontend.declare_war_target;
					player && target_country && target_country < data.catalog.countries.size()) {
				auto& c = data.catalog;
				const auto cb_key = frontend.declare_war_cb;
				frontend.declare_war_target = 0;
				preview_declare_war(c, unsigned(player), unsigned(target_country), cb_key, cb_key.empty());
				auto const& cb = c.wars.back().casus_belli;
				frontend.recruit_message = L"War declared on " + c.countries[target_country].name +
					(cb.empty() ? std::wstring(L" without a casus belli (-2 stability).") : L" (" + simple_fs::utf8_to_native(cb) + L").");
				frontend.invalidate();
			}
			break;
		case preview_ui_action::declare_war_cancel:
			frontend.declare_war_target = 0;
			frontend.invalidate();
			break;
		case preview_ui_action::parliament_open:
			// The reform view's parliament button: the parliament window (parliament.gui), toggled.
			frontend.parliament_open = !frontend.parliament_open && frontend.playing_country() &&
				preview_has_parliament(data.catalog, unsigned(frontend.playing_country()));
			frontend.parliament_choosing = false;
			frontend.invalidate();
			break;
		case preview_ui_action::parliament_close:
			frontend.parliament_open = frontend.parliament_choosing = false;
			frontend.invalidate();
			break;
		case preview_ui_action::parliament_start:
			// Start Debate: the issue list (select_new_issue_window), drawn when none is on offer (eu4_preview_parliament.hpp).
			if(const auto player = frontend.playing_country(); player && frontend.parliament_open) {
				auto& parliament = data.catalog.parliaments[unsigned(player)];
				if(preview_parliament_can_start(data.catalog, parliament)) {
					if(parliament.offered.empty()) preview_parliament_offer(data.catalog, unsigned(player), event_dice);
					frontend.parliament_choosing = true;
					frontend.invalidate();
				}
			}
			break;
		case preview_ui_action::parliament_issue:
			// An issue's Select (argument: its row, one-based): the debate starts and each seat rolls its backing.
			if(const auto player = frontend.playing_country(); player && target.argument && target.argument <= frontend.parliament_issue_rows.size()) {
				preview_parliament_start_debate(data.catalog, unsigned(player), frontend.parliament_issue_rows[target.argument - 1], event_dice);
				frontend.parliament_choosing = false;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::parliament_reset:
			// Reset: the debate is dropped and the reset cooldown starts (preview_parliament_reset).
			if(const auto player = frontend.playing_country(); player && frontend.parliament_open) {
				preview_parliament_reset(data.catalog, unsigned(player), event_dice);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::parliament_bribe:
			// A seat's bribe button (argument: the seat's province): its bribe is paid and the seat backs the issue.
			if(const auto player = frontend.playing_country(); player && target.argument) {
				auto const& backing = data.catalog.parliaments[unsigned(player)].backing;
				const auto seat = std::ranges::find(backing, uint16_t(target.argument), &std::pair<uint16_t, bool>::first);
				if(seat != backing.end()) preview_parliament_bribe(data.catalog, unsigned(player), size_t(seat - backing.begin()), event_dice);
				frontend.invalidate();
			}
			break;
		case preview_ui_action::parliament_back:
			frontend.parliament_choosing = false;
			frontend.invalidate();
			break;
		case preview_ui_action::war_overview_close:
			frontend.war_overview_enemy = 0;
			frontend.invalidate();
			break;
		case preview_ui_action::war_overview_peace:
			// goto_peace_view: the peace offer to the war's enemy leader, in its diplomacy view.
			if(const auto enemy = frontend.war_overview_enemy; enemy && enemy < data.catalog.countries.size() && frontend.playing_country()) {
				frontend.war_overview_enemy = 0;
				frontend.open_diplomacy(enemy);
				frontend.open_peace(enemy);
				refresh_peace_map();
				frontend.invalidate();
			}
			break;
		case preview_ui_action::declare_war:
			if(const auto player = frontend.playing_country(), target_country = frontend.diplomacy_country();
					player && target_country && target_country != player && target_country < data.catalog.countries.size()) {
				auto& c = data.catalog;
				const bool early = state.current_date.value < sys::date({1444, 11, 11}, state.start_date).value + c.defines.get_int("NDiplomacy.DAYS_TO_DECLARE_WAR", 30);
				const bool subject = std::ranges::any_of(c.countries[player].subjects, [&](auto const& s) { return s.first == target_country; }) ||
					std::ranges::any_of(c.countries[target_country].subjects, [&](auto const& s) { return s.first == player; });
				// At war: the button is EU4's peace offer. The first press opens the peace window; its Send (peace_send) comes
				// back here. At 100% war score the demands are enforced; below that the enemy accepts by the AI's own rule
				// (preview_ai_deal_acceptance_of, FUN_1401bf150) or refuses with its reasons.
				if(preview_at_war(c, player, target_country) && frontend.peace_target != target_country) {
					frontend.open_peace(target_country);
					refresh_peace_map();
					selected_army = -1;
					selected_armies.clear();
					frontend.selected_army = -1;
				} else if(preview_at_war(c, player, target_country)) {
					size_t index = c.wars.size();
					bool attacking = false;
					for(size_t w = 0; w < c.wars.size(); ++w) {
						auto const& war = c.wars[w];
						const bool a_side = std::ranges::find(war.attackers, unsigned(player)) != war.attackers.end() &&
							std::ranges::find(war.defenders, unsigned(target_country)) != war.defenders.end();
						const bool d_side = std::ranges::find(war.defenders, unsigned(player)) != war.defenders.end() &&
							std::ranges::find(war.attackers, unsigned(target_country)) != war.attackers.end();
						if(a_side || d_side) { index = w; attacking = a_side; break; }
					}
					if(index < c.wars.size()) {
						const double score = preview_war_score(c, c.wars[index], attacking);
						const auto offered = preview_peace_terms_of(c, c.wars[index], frontend.peace_selected);
						const auto judged = preview_ai_deal_acceptance_of(c, c.wars[index], unsigned(target_country), score,
							offered.cost + preview_peace_gold_cost(c, c.wars[index], attacking, frontend.peace_gold_steps), frontend.peace_selected);
						if(score < 100.0 && judged.value <= 0) {
							// Refused: nothing changes. The reasons are the acceptance's terms.
							std::wostringstream text;
							text.imbue(std::locale::classic());
							text << c.countries[target_country].name << L" refuses (acceptance " << judged.value << L"): war score " << judged.score
								<< L", enthusiasm " << judged.enthusiasm << L", demands worth " << judged.cost << L"% war score";
							if(judged.unoccupied_forts) text << L"; it holds forts covering a demanded province";
							text << L".";
							frontend.recruit_message = text.str();
						} else if(const double dip = preview_peace_dip_cost(c, preview_peace_terms_of(c, c.wars[index], frontend.peace_selected));
								c.countries[player].military.power[1] < dip) {
							frontend.recruit_message = L"The peace costs " + std::to_wstring(int(dip)) + L" diplomatic power.";
						} else {
							const double gold_cost = preview_peace_gold_cost(c, c.wars[index], attacking, frontend.peace_gold_steps);
							if(preview_peace_terms_of(c, c.wars[index], frontend.peace_selected).cost + gold_cost > 100.0) {
								frontend.recruit_message = L"The demands are worth more than 100% war score.";
								frontend.invalidate();
								break;
							}
							c.countries[player].military.power[1] -= preview_peace_dip_cost(c, preview_peace_terms_of(c, c.wars[index], frontend.peace_selected));
							double taken = 0;
							const auto chosen = frontend.peace_selected;
							// Gold: the loser pays its loans' worth to the winner (treasury may go negative; loans not modelled).
							if(frontend.peace_gold_steps) {
								const double gold = double(frontend.peace_gold_steps) * preview_loan_size(c, unsigned(target_country));
								c.countries[target_country].military.treasury -= gold;
								c.countries[player].military.treasury += gold;
							}
							const auto owners_before = c.owners, controllers_before = c.controllers;
							const auto changed = preview_enforce_peace(c, index, attacking, &taken, &chosen);
							// set_province_ownership redraws and recounts only from the former values, so they are put back first.
							for(const auto p : changed) {
								const unsigned owner = c.owners[p], controller = c.controllers[p];
								c.owners[p] = owners_before[p]; c.controllers[p] = controllers_before[p];
								set_province_ownership(p, owner, controller);
							}
							preview_aggregate_economy(c); // the countries' economies from their new provinces
							// The truce runs from today for preview_truce_months.
							auto ymd = state.current_date.to_ymd(state.start_date);
							const int months = preview_truce_months(c, taken);
							const int total = int(ymd.month) - 1 + months;
							ymd.year = uint16_t(ymd.year + total / 12);
							ymd.month = uint16_t(total % 12 + 1);
							const auto until = sys::date(ymd, state.start_date);
							c.truces.push_back({unsigned(player), unsigned(target_country), until.value});
							frontend.recruit_message = (score < 100.0 ? c.countries[target_country].name + L" accepts the peace" :
								L"Peace enforced on " + c.countries[target_country].name) + L"; truce for " + std::to_wstring(months) + L" months.";
							frontend.peace_target = 0;
							refresh_peace_map();
						}
					}
				}
				else if(early) frontend.recruit_message = L"No war may be declared in the first 30 days.";
				else if(std::ranges::any_of(c.truces, [&](auto const& t) {
						return ((t.first == player && t.second == target_country) || (t.first == target_country && t.second == player)) &&
							state.current_date.value < t.until; }))
					frontend.recruit_message = L"There is a truce with " + c.countries[target_country].name + L".";
				else if(preview_allied(c, player, target_country) || subject) frontend.recruit_message = L"You cannot declare war on an ally or a subject.";
				else frontend.open_declare_war(unsigned(target_country)); // EU4's DeclareWarDialog: pick the casus belli, then confirm
				frontend.invalidate();
			}
			break;
		case preview_ui_action::army_close:
			selected_army = -1;
			selected_armies.clear();
			frontend.reorg_open = false;
			frontend.selected_army = -1;
			frontend.invalidate();
			break;
		case preview_ui_action::recruit:
			if(const auto player = frontend.playing_country(); player && selected && target.argument >= 1 && target.argument <= 7) {
				const auto refused = preview_recruit(data.catalog, selected, player, target.argument - 1);
				static constexpr std::array<wchar_t const*, 7> kinds{L"Infantry regiment", L"Cavalry regiment", L"Artillery regiment",
					L"Heavy ship", L"Light ship", L"Galley", L"Transport"};
				frontend.recruit_message = refused.empty() ? std::wstring(kinds[target.argument - 1]) + L" queued: " +
					std::to_wstring(preview_recruit_days(data.catalog, size_t(target.argument - 1))) + L" days" : refused;
				frontend.invalidate();
			}
			break;
		case preview_ui_action::inspect_owner:
			if(selected && selected < data.catalog.owners.size())
				frontend.inspect_owner(data.catalog.owners[selected]);
			break;
		case preview_ui_action::management:
			if(target.argument < unsigned(preview_management_page::count))
				frontend.open_management(preview_management_page(target.argument));
			break;
		case preview_ui_action::map_modes: choose_map_mode(); break;
		case preview_ui_action::map_mode:
			if(target.argument < unsigned(preview_map_mode::count)) select_map_mode(preview_map_mode(target.argument));
			break;
		// EU4's primary map mode slots: a click shows the slot's mode, or the next of its modes when that one is showing
		// already (ADD_MAPMODE_TT); an empty slot opens the list to add one. Modes Mercator does not draw only change the slot.
		case preview_ui_action::map_mode_slot: {
			auto& f = frontend;
			const auto slot = target.argument;
			if(slot >= f.slot_modes.size()) break;
			if(f.slot_modes[slot].empty()) { f.open_mapmode_list(0x40, slot); f.invalidate(); break; }
			const auto* shown = f.eu4_map_mode_of(f.slot_shows(slot));
			if(shown && shown->mode == map_mode && f.slot_modes[slot].size() > 1) {
				f.slot_shown[slot] = (f.slot_shown[slot] + 1) % f.slot_modes[slot].size();
				shown = f.eu4_map_mode_of(f.slot_shows(slot));
			}
			if(shown && shown->mode != preview_map_mode::count) select_map_mode(shown->mode);
			f.invalidate();
			break;
		}
		case preview_ui_action::map_mode_category:
			frontend.open_mapmode_list(target.argument);
			frontend.invalidate();
			break;
		case preview_ui_action::map_mode_pick: {
			auto& f = frontend;
			const auto* picked = f.eu4_map_mode_of(target.argument);
			if(!picked) break;
			if(f.mapmode_list & 0x40) { // added to the slot, which then shows it; back to the slot's list
				auto& modes = f.slot_modes[f.mapmode_list_slot];
				auto at = std::ranges::find(modes, picked->id);
				if(at == modes.end()) { modes.push_back(picked->id); at = modes.end() - 1; }
				f.slot_shown[f.mapmode_list_slot] = size_t(at - modes.begin());
				f.open_mapmode_list(0x20, f.mapmode_list_slot);
			} else if(f.mapmode_list & 0x20) {
				auto const& modes = f.slot_modes[f.mapmode_list_slot];
				if(const auto at = std::ranges::find(modes, picked->id); at != modes.end()) f.slot_shown[f.mapmode_list_slot] = size_t(at - modes.begin());
			}
			if(picked->mode != preview_map_mode::count) select_map_mode(picked->mode);
			f.invalidate();
			break;
		}
		case preview_ui_action::map_mode_remove: {
			auto& f = frontend;
			auto& modes = f.slot_modes[f.mapmode_list_slot];
			if(target.argument < modes.size()) {
				modes.erase(modes.begin() + target.argument);
				auto& shown = f.slot_shown[f.mapmode_list_slot];
				if(shown > target.argument || shown >= modes.size()) shown = shown ? shown - 1 : 0;
			}
			f.open_mapmode_list(0x20, f.mapmode_list_slot, false); // stays open, rebuilt
			f.invalidate();
			break;
		}
		case preview_ui_action::map_mode_add:
			frontend.open_mapmode_list(0x40, target.argument);
			frontend.invalidate();
			break;
		case preview_ui_action::map_mode_list_close:
			frontend.close_mapmode_list();
			frontend.invalidate();
			break;
		case preview_ui_action::close:
			frontend.close_province();
			selected = 0;
			state.map_state.set_selected_province(province::from_map_id(0));
			update_label();
			break;
		case preview_ui_action::toggle: frontend.toggle_widget(target.argument); break;
		case preview_ui_action::quit: PostMessageW(hwnd, WM_CLOSE, 0, 0); break;
		// The settings window's Shadows checkbox: flips the setting and saves it (an environment override is not saved).
		case preview_ui_action::toggle_shadows:
			graphics.shadows = !graphics.shadows;
			frontend.shadows_on = graphics.shadows;
			if(!graphics.overridden) preview_write_graphics_settings(graphics_settings_path, graphics);
			frontend.invalidate();
			break;
		case preview_ui_action::zoom_in: zoom(1.18f); break;
		case preview_ui_action::zoom_out: zoom(1.f / 1.18f); break;
		default: break;
		}
	}
	// MERCATOR_STATE_DUMP: each country's state after a run (treasury, stability, prestige, flags, modifiers, privileges,
	// crown land, decisions taken), to check that a speed-up or the simulation thread leaves the results unchanged.
	void write_state_dump(char const* state_path) {
		// <path>.revolts: each rebel faction brewing from unrest: country, type, key, progress (%) and its provinces.
		{
			std::ofstream revolts(std::string(state_path) + ".revolts");
			for(auto const& f : data.catalog.revolt_factions) {
				revolts << data.catalog.countries[f.country].tag << ' ' << data.catalog.rebel_types[f.type].key << ' ' << (f.key.empty() ? "-" : f.key) << ' ' << f.progress / 1000 << " :";
				for(const auto p : f.provinces) revolts << ' ' << data.catalog.province_profiles[p].original_id;
				revolts << '\n';
			}
		}
		// <path>.wars: each active war's parties with their 21 loss values (preview_catalog::war::participants), rounded.
		{
			std::ofstream wars(std::string(state_path) + ".wars");
			for(auto const& w : data.catalog.wars) {
				wars << simple_fs::native_to_utf8(w.name) << '\n';
				for(auto const& p : w.participants) {
					wars << "  " << (p.country < data.catalog.countries.size() ? data.catalog.countries[p.country].tag : std::string("?"));
					for(const double v : p.losses) wars << ' ' << std::llround(v);
					wars << '\n';
				}
			}
		}
		// <path>.gov: each country's government values (meritocracy, devotion, horde unity, republican tradition) and
		// whether its government has meritocracy / devotion.
		{
			std::ofstream gov(std::string(state_path) + ".gov");
			for(auto const& k : data.catalog.countries)
				if(k.owned)
					gov << k.tag << " merit=" << k.meritocracy << (k.gov_meritocracy ? "*" : "") << " devotion=" << k.devotion << (k.gov_devotion ? "*" : "")
						<< " horde_unity=" << k.horde_unity << " republican_tradition=" << k.republican_tradition << '\n';
			auto const& c = data.catalog;
			gov << "celestial emperor=" << (c.celestial_emperor && c.celestial_emperor < c.countries.size() ? c.countries[c.celestial_emperor].tag : std::string("-"))
				<< " mandate=" << c.celestial_mandate << " decree=" << (c.celestial_decree.empty() ? std::string("-") : c.celestial_decree) << '\n';
		}
		std::ofstream dump(state_path);
		dump.precision(17);
		for(auto const& k : data.catalog.countries) {
			if(!k.owned) continue;
			std::vector<std::string> flags;
			for(auto const& [f, day] : k.flag_dates) flags.push_back(f + "@" + std::to_string(day));
			std::ranges::sort(flags);
			dump << k.tag << ' ' << k.military.treasury << ' ' << k.stability << ' ' << k.prestige << ' ' << k.legitimacy << ' ' << k.crown_land;
			for(auto const& f : flags) dump << ' ' << f;
			for(auto const& m : k.timed_modifiers) dump << " m:" << m.name << '@' << m.until;
			for(auto const& pk : k.privilege_keys) dump << " p:" << pk;
			dump << '\n';
		}
		for(auto const& [who, which] : data.catalog.decisions_taken) dump << "decision " << who << ' ' << which << '\n';
		// Countries with active policies: the three powers, then each policy's key and the day it was enacted.
		for(auto const& k : data.catalog.countries) {
			if(!k.owned || k.active_policies.empty()) continue;
			dump << "policies " << k.tag << ' ' << k.military.power[0] << ' ' << k.military.power[1] << ' ' << k.military.power[2];
			for(auto const& a : k.active_policies) dump << ' ' << data.catalog.policies[a.policy].key << '@' << a.day;
			dump << '\n';
		}
		// States with prosperity, sorted: area|owner tag and the value.
		{
			std::vector<std::pair<std::string, double>> rows;
			for(auto const& [key, value] : data.catalog.state_prosperity) {
				if(value <= 0) continue;
				const auto bar = key.rfind('|');
				const auto owner = unsigned(std::stoul(key.substr(bar + 1)));
				rows.emplace_back(key.substr(0, bar) + "|" + (owner < data.catalog.countries.size() ? data.catalog.countries[owner].tag : std::string("?")), value);
			}
			std::ranges::sort(rows);
			for(auto const& [key, value] : rows) dump << "prosperity " << key << ' ' << value << '\n';
		}
		dump << "pending " << data.catalog.pending_events.size() << " wars " << data.catalog.wars.size() << '\n';
		{
			size_t claims = 0, own = 0, dead = 0;
			for(size_t p = 0; p < data.catalog.province_profiles.size(); ++p)
				for(const auto c : data.catalog.province_profiles[p].claim_countries) {
					++claims;
					own += p < data.catalog.owners.size() && data.catalog.owners[p] == c;
					dead += c < data.catalog.countries.size() && !data.catalog.countries[c].owned;
				}
			size_t missions = 0, mission_countries = 0;
			for(auto const& k : data.catalog.countries) {
				const auto done = size_t(std::ranges::count_if(k.missions, [](auto const& m) { return m.completed; }));
				missions += done;
				mission_countries += done > 0;
			}
			dump << "claims " << claims << " fabricated " << data.catalog.fabricated_claims.size() << " fabricating " << data.catalog.fabrications.size()
				<< " missions_completed " << missions << " countries " << mission_countries << " own " << own << " dead " << dead << '\n';
			for(auto const& k : data.catalog.countries) {
				if(!k.owned || k.allies.empty()) continue;
				dump << "allies " << k.tag;
				for(const auto ally : k.allies) if(ally < data.catalog.countries.size()) dump << ' ' << data.catalog.countries[ally].tag;
				dump << '\n';
			}
			{
				size_t entries = 0, over25 = 0, over50 = 0;
				double sum = 0;
				for(auto const& k : data.catalog.countries)
					for(auto const& op : k.opinions)
						if(op.modifier == "aggressive_expansion" && op.value != 0) { ++entries; over25 += op.value <= -25; over50 += op.value <= -50; sum += op.value; }
				dump << "aggressive_expansion entries " << entries << " le25 " << over25 << " le50 " << over50 << " sum " << sum << '\n';
				std::vector<std::pair<size_t, double>> by(data.catalog.countries.size());
				for(auto const& k : data.catalog.countries)
					for(auto const& op : k.opinions)
						if(op.modifier == "aggressive_expansion" && op.value != 0 && op.target < by.size()) { ++by[op.target].first; by[op.target].second += op.value; }
				for(size_t t = 0; t < by.size(); ++t)
					if(by[t].first) dump << "aggressive_expansion_by " << data.catalog.countries[t].tag << ' ' << by[t].first << ' ' << by[t].second << '\n';
			}
			{
				size_t scores = 0, domineering = 0, subjects = 0, hostile = 0, claims_held = 0, forts_held = 0, marriages = 0, alliance_ends = 0, guarantees = 0, networks = 0, spying = 0, improving = 0, networks_20 = 0;
				std::vector<int> building_sizes;
				for(auto const& prof : data.catalog.province_profiles) claims_held += prof.claim_countries.size();
				for(auto const& k : data.catalog.countries) {
					if(!k.owned) continue;
					hostile += k.ai_hostile.size();
					forts_held += size_t(k.forts);
					scores += k.ai_vassal_score.size();
					domineering += k.ai_domineering.size();
					subjects += k.overlord != 0;
					marriages += k.royal_marriages.size();
					alliance_ends += k.allies.size();
					guarantees += k.guaranteed_by.size();
					networks += k.spy_networks.size();
					for(auto const& [t, v] : k.spy_networks) { networks_20 += v >= 2000; if(std::ranges::find(k.spying, t) != k.spying.end()) building_sizes.push_back(v); }
					spying += k.spying.size();
					improving += k.improving.size();
				}
				size_t scored_total = 0, scored_countries = 0, wanted_total = 0;
				for(auto const& k : data.catalog.countries)
					if(k.owned) { scored_total += k.ai_scored.size(); scored_countries += !k.ai_scored.empty(); wanted_total += k.ai_wanted.size(); }
				// MERCATOR_CONQ_DUMP: each AI's wanted and scored provinces (EU4 ids) as `conq TAG id:value ...`, for the
				// save's ai conquer_prov.
				if(std::getenv("MERCATOR_CONQ_DUMP"))
					for(auto const& k : data.catalog.countries) {
						if(!k.owned || (k.ai_wanted.empty() && k.ai_scored.empty())) continue;
						dump << "conq " << k.tag;
						for(auto const& [p, v] : k.ai_wanted) dump << " " << data.catalog.province_profiles[p].original_id << ":" << v;
						for(auto const& [p, v] : k.ai_scored) dump << " " << data.catalog.province_profiles[p].original_id << ":" << v;
						dump << "\n";
					}
				dump << "conquer_prov " << scored_total << " countries " << scored_countries << " wanted " << wanted_total << ' ';
				dump << "vassal_scores " << scores << " domineering " << domineering << " subjects " << subjects << " hostile " << hostile << " claims " << claims_held << " forts " << forts_held
					<< " alliances " << alliance_ends / 2 << " royal_marriages " << marriages / 2 << " guarantees " << guarantees
					 << " spy_networks " << networks << " at_20 " << networks_20 << " spying " << spying << " improving " << improving;
				std::ranges::sort(building_sizes);
				for(const int q : {1, 4, 7, 9}) if(!building_sizes.empty()) dump << " p" << q * 10 << ' ' << building_sizes[building_sizes.size() * q / 10];
				dump << '\n';
			}
			// Coalitions: the members against each target, and each AI's preferred target and score (points).
			for(auto const& k : data.catalog.countries) {
				if(k.coalition_members.empty()) continue;
				dump << "coalition " << k.tag;
				for(const auto m : k.coalition_members) if(m < data.catalog.countries.size()) dump << ' ' << data.catalog.countries[m].tag;
				dump << '\n';
			}
			for(auto const& k : data.catalog.countries)
				if(k.owned && k.preferred_coalition_target && k.preferred_coalition_target < data.catalog.countries.size())
					dump << "preferred_coalition " << k.tag << ' ' << data.catalog.countries[k.preferred_coalition_target].tag << ' ' << k.preferred_coalition_score / 1000.0 << '\n';
		}
	}
	// One day of the simulation: the authoritative catalog (sim_catalog()) at sim_date, for sim_player. It touches no
	// interface state; what the interface must redo is queued (ownership_view_queue, day_effects) and applied on the
	// interface thread (apply_day_effects). It runs on the simulation thread when there is one (start_sim_worker), else
	// from update_calendar; the same days give the same state either way.
	bool simulate_day() {
		auto& sim = sim_catalog();
		preview_sampler::start_from_environment(int(sim.today));
		const preview_clock_profile _day("~day total");
		const unsigned day_player = sim_player; // the day's player, fixed for the day
		if(!advance_sim_date()) return false;
		++sim.campaign_tick;
		{
			const auto month = sim_date.to_ymd(state.start_date).month;
			sim.winter_season = month == 12 || month <= 2;
		}
		// Other human seats (multiplayer labs): MERCATOR_HUMAN_TAGS=TAG,TAG marks those countries as humans for every AI pass
		// (catalog.humans, preview_human); their commands come from the caller through the preview_* actions.
		if(!sim.start_tick_done)
			if(char const* tags = std::getenv("MERCATOR_HUMAN_TAGS"); tags && *tags) {
				sim.humans.assign(sim.countries.size(), 0);
				std::string list = tags;
				for(size_t at = 0; at <= list.size();) {
					const size_t comma = std::min(list.find(',', at), list.size());
					const std::string tag = list.substr(at, comma - at);
					for(size_t id = 1; id < sim.countries.size(); ++id) if(sim.countries[id].tag == tag) sim.humans[id] = 1;
					at = comma + 1;
				}
			}
		if(!sim.start_tick_done) { sim.player = day_player; preview_neighbor_tech_month(sim); preview_start_month_tick(sim); } // the new game's monthly update
		{ const preview_clock_profile _p("advance_military_day"); preview_advance_military_day(sim, military_dice, map_size_texels()); }
		// Merchants on their way arrive when their days run out; trade then counts them.
		{
			bool arrived = false;
			for(auto& c : sim.countries)
				for(auto& m : c.merchants_placed)
					if(m.days_left && --m.days_left == 0) arrived = true;
			if(arrived) { const preview_clock_profile _p("refresh_trade"); preview_refresh_trade(sim); }
		}
		preview_colonists_day(sim); // colonists arrive on their day

		for(const auto [province, controller] : preview_advance_sieges(sim, military_dice)) {
			simulate_ownership(province, sim.owners[province], controller);
			if(controller && controller == sim.rebel_country) preview_rebels_siege_won(sim, province, &event_dice); // siege_won_effect
		}
		{ const preview_clock_profile _p("revolts_day"); preview_revolts_day(sim, event_dice); } // factions at 100% rise (FUN_140a86000)
		preview_log_state_messages(sim); // the humans' war, peace and stability messages
		{ const preview_clock_profile _p("rebels_day"); preview_rebels_day(sim, map_size_texels()); } // rebel factions and armies
		{ const preview_clock_profile _p("expire_country_modifiers"); preview_expire_country_modifiers(sim, sim_date.value); } // timed country modifiers run out
		{ const preview_clock_profile _p("great_project_modifiers"); preview_great_project_modifiers(sim, int(sim_date.to_ymd(state.start_date).year)); } // monuments' tier modifiers for their owners
		sim.today = preview_day(sim_date.value);
		preview_advance_great_projects(sim); // great project upgrades whose end date has come raise their tier
		{ const preview_clock_profile _p("place_historical_advisors"); preview_place_historical_advisors(sim, int(sim_date.value)); } // history/advisors join pools
		{ const preview_clock_profile _p("advance_rulers"); preview_advance_rulers(sim, event_dice); } // natural deaths of rulers and heirs, heir births
		{ const preview_clock_profile _p("advance_leaders"); preview_advance_leaders(sim); } // leader deaths (FUN_140868e80)
		if(const auto ymd = sim_date.to_ymd(state.start_date); ymd.month == 12 && ymd.day == 31)
			preview_refresh_tolerance_legitimacy(sim); // before the day's marriages (inferred, see preview_religion_tolerance)
		for(auto const& m : sim.rolled_marriages)
			if(m.day == int(sim.today)) preview_form_royal_marriage(sim, m.first, m.second);
		preview_replay_hires(sim);
		preview_replay_recruits(sim);
		{ const preview_clock_profile _p("ai_budget_funds"); preview_ai_budget_funds(sim, day_player, sim_date.to_ymd(state.start_date).day == 1); }
		for(auto& r : sim.rolled_autonomy_cuts) { // comparison mode: the save's AI autonomy cuts, retried until allowed
			if(!r.done && r.day <= int(sim.today))
				r.done = preview_change_autonomy(sim, r.country, r.province, false, sim.today);
		}
		for(auto& r : sim.rolled_event_modifiers)
			if(!r.done && r.country < sim.countries.size() && sim.countries[r.country].owned)
				r.done = preview_add_country_modifier(sim, r.country, r.name, sim.today, r.until < 0 ? -1 : std::max(1, r.until - int(sim.today)));
		for(auto const& [id, level] : sim.rolled_stability_loss) {
			if(id >= sim.countries.size() || !sim.countries[id].owned || sim.countries[id].stability <= level) continue;
			if(std::ranges::any_of(sim.rolled_deaths, [&](auto const& r) { return r.country == id && r.day >= int(sim.today); })) continue;
			preview_set_stability(sim, id, level);
		}
		for(auto const& r : sim.rolled_deaths) {
			if(r.day != int(sim.today)) continue;
			auto& k = sim.countries[r.country];
			if(!k.owned) continue;
			if(r.heirless) { k.heir.clear(); k.heir_birth = INT_MIN; k.heir_claim = 0; k.heir_personalities.clear(); }
			preview_kill_ruler(sim, r.country, &event_dice);
			if(!k.ruler.empty() && !k.regency) {
				if(r.skills[0] >= 0) k.ruler_skills = {r.skills[0], r.skills[1], r.skills[2]};
				if(!r.personalities.empty()) { k.ruler_personalities = r.personalities; preview_sync_personality_modifiers(sim); }
			}
		}
		if(std::ranges::any_of(sim.countries, [&](auto const& k) { return k.transfer_trade_to && k.transfer_trade_day == int(sim.today); })) {
			const preview_clock_profile _p("refresh_trade");
			preview_refresh_trade(sim);
		}
		// The AI's crown land interactions, daily (FUN_1400a00e0's pass; the 1445 save: 453 seizures on 1444.11.12, the
		// first day, and 6 heirless theocracies on 11.13-14, after theocracy.1 gave them an heir).
		// Estate loyalty drifts on each country's own day of the month (preview_estate_loyalty_month), before the AI's crown
		// land pass; the first day also runs the start day's countries (the start date itself is not a simulated day here).
		{
			const preview_clock_profile _p("estate_loyalty_month");
			const auto ymd = sim_date.to_ymd(state.start_date);
			// Kept in the catalog (not a static), so a resumed campaign does not run the start day's pass again.
			if(!sim.estate_start_day_done && ymd.day > 1) preview_estate_loyalty_month(sim, int(ymd.day) - 2);
			sim.estate_start_day_done = true;
			preview_estate_loyalty_month(sim, int(ymd.day) - 1);
		}
		{ const preview_clock_profile _p("ai_estate_pass"); preview_ai_estate_pass(sim, day_player); } // privileges, then crown land interactions
		{ const preview_clock_profile _p("estate_agendas_day"); preview_estate_agendas_day(sim, int(sim_date.to_ymd(state.start_date).year), event_dice); }
		// on_heir_needed_theocracy ("country : no heir in theocracy", common/on_actions): a theocracy without an heir. Fired
		// daily here (its cadence in eu4.exe is not traced); theocracy.1's own trigger (in_theocracy_heir_selection, the
		// 40-day theocracy_heir_counter) keeps it from repeating. The 1445 save: the 22 heirless theocracies with an heir
		// attribute took theocracy.1 on 1444.11.12, the first day.
		for(unsigned id = 1; id < sim.countries.size(); ++id) {
			auto const& k = sim.countries[id];
			if(k.owned && k.gov_known && k.gov_devotion && k.heir.empty()) preview_fire_on_action(sim, "on_heir_needed_theocracy", id, &event_dice);
		}
		{ const preview_clock_profile _p("expire_opinions"); preview_expire_opinions(sim); } // opinion modifiers whose months ran out
		{
			// Mean-time-to-happen events: each country rolls once a month, on day (its index mod 28) + 1 (the month's work
			// spread over its days). The player's events go to the event window, the others' to the AI.
			const auto ymd = sim_date.to_ymd(state.start_date);
			{
				std::vector<unsigned> rolling;
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(sim.countries[id].owned && int(id % 28) + 1 == ymd.day) rolling.push_back(id);
				const preview_clock_profile _p("roll_events");
				preview_roll_events_for(sim, rolling, ymd.year, event_dice);
			}
			// The AI's strategy lists exist from the start for every AI: England1444_11_13, saved on the second day, holds
			// conquer_prov for 593 AIs (docs/EU4_AI_TRACE.md), not only for those whose monthly day has come. So the first
			// simulated day makes them all; afterwards each country's monthly turn below refreshes its own.
			if(!sim.ai_wants_started) {
				sim.ai_wants_started = true;
				const preview_clock_profile _w("ai_decisions: mission wants");
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(!preview_human(sim, id, day_player) && sim.countries[id].owned) preview_ai_mission_wants(sim, id, int(ymd.year));
			}
			// AI decisions: once a month per country, on the day (its index mod the month's length) + 1 (FUN_1400b0fa0).
			{
				static constexpr int month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
				const int days = month_days[std::clamp(int(ymd.month) - 1, 0, 11)];
				const preview_clock_profile _p("ai_decisions");
				// Each country: its decision, then its mission wants (the strategy update, monthly here; its cadence is not
				// traced). The decisions are picked on all cores (preview_parallel_picks); the wants never change what a
				// trigger reads, so they run in order between the applies, as in a plain loop. Countries that are not owned
				// are skipped by both (checked when their turn comes, as before).
				std::vector<unsigned> due;
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(!preview_human(sim, id, day_player) && int(id % unsigned(days)) + 1 == int(ymd.day)) due.push_back(id);
				size_t wants_next = 0;
				const auto wants_until = [&](size_t upto) {
					const preview_clock_profile _w("ai_decisions: mission wants");
					for(; wants_next < upto; ++wants_next) preview_ai_mission_wants(sim, due[wants_next], int(ymd.year));
				};
				const auto today = preview_day(sim_date.value);
				preview_parallel_picks<int>(due,
					[&](unsigned id) { return preview_ai_pick_decision(sim, id, int(ymd.year)) + 1; },
					[&](unsigned id, int pick) {
						const size_t at = size_t(std::ranges::find(due, id) - due.begin());
						wants_until(at);
						preview_ai_take_decision(sim, id, size_t(pick - 1), today, int(ymd.year));
						wants_until(at + 1);
					});
				wants_until(due.size());
				// AI missions: on the days whose day of the month (from 0) is the country's index mod 15 (FUN_1400a32f0).
				// The readiness checks only read the game, so they run on all cores (preview_parallel_picks: after a country
				// completes a mission, the ones after it are checked again), the completions in country order.
				{
					const preview_clock_profile _m("ai_decisions: missions");
					std::vector<unsigned> mission_due;
					for(unsigned id = 1; id < sim.countries.size(); ++id)
						if(sim.countries[id].owned && !preview_human(sim, id, day_player) && int(id % 15) == (int(ymd.day) - 1) % 15) mission_due.push_back(id);
					preview_parallel_picks<std::optional<std::vector<size_t>>>(mission_due,
						[&](unsigned id) { auto ready = preview_ai_ready_missions(sim, id, int(ymd.year)); return ready.empty() ? std::nullopt : std::optional(std::move(ready)); },
						[&](unsigned id, std::optional<std::vector<size_t>> const& ready) {
							for(const auto i : *ready) preview_complete_mission(sim, id, i, preview_day(sim_date.value), int(ymd.year));
						});
				}
			// AI debasing: daily on 4 days in 5 (the country's index mod 5 differs from the day's; FUN_1400b0fa0).
			for(unsigned id = 1; id < sim.countries.size(); ++id)
				if(sim.countries[id].owned && !preview_human(sim, id, day_player) && int(id % 5) != int(sim_date.value % 5)) {
					// Comparison runs: the save's stability buys, as soon as the power covers them (before the debase test).
					if(const auto want = sim.rolled_stability.find(id); want != sim.rolled_stability.end()) {
						auto& k = sim.countries[id];
						const double cost = preview_stability_cost(sim.defines, k);
						if(k.stability < want->second && k.military.power[0] >= cost) {
							k.military.power[0] -= cost;
							preview_set_stability(sim, id, k.stability + 1.0);
						}
					}
					preview_ai_debase(sim, id, int(sim_date.value));
				}
			}
			std::erase_if(sim.pending_events, [&](auto const& p) { return !preview_find_event(sim, p.id); });
			if(!sim.pending_events.empty()) day_effects.invalidate = true;
		}
		if(!sim.startup_fired) {
			// on_startup fires once for every country at the game's start (save_global_event_target_as = EmperorOfChina ...).
			sim.startup_fired = true;
			// Every country's disaster slots, zeroed, as the country reset FUN_1402e1a30 leaves them (a restored save keeps its own).
			for(auto& k : sim.countries) {
				if(k.disaster_progress.empty()) k.disaster_progress.assign(sim.disasters.size(), 0);
				if(k.disaster_moving.empty()) k.disaster_moving.assign(sim.disasters.size(), 0);
			}
			// MERCATOR_UNDECIDED_DUMP=<file>: count the leaf conditions left undecided during the run (written with the economy dump).
			if(std::getenv("MERCATOR_UNDECIDED_DUMP")) { static std::unordered_map<std::string, size_t> undecided; preview_undecided_keys = &undecided; }
			assign_port_seas();
			{ const preview_clock_profile _p("run_history_effects"); preview_run_history_effects(sim); } // once: country history effects the record does not read
			{ const preview_clock_profile _p("start_validate_reforms"); preview_start_validate_reforms(sim); } // reforms whose potential fails at the start
			{ const preview_clock_profile _p("start_ai_personalities"); preview_start_ai_personalities(sim, day_player, event_dice); }
			{ const preview_clock_profile _p("start_factions"); preview_start_factions(sim); } // factions' start influence, the top one's modifier
			{ const preview_clock_profile _p("sync_estate_modifiers"); preview_sync_estate_modifiers(sim); } // estates' country modifiers by loyalty and influence
			{ const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); }
			{ const preview_clock_profile _p("start_institutions"); preview_start_institutions(sim); } // also registers the start's states (catalog.states)
			{ const preview_clock_profile _p("rank_great_powers"); preview_rank_great_powers(sim); }
			{ const preview_clock_profile _p("trading_bonus_month"); preview_trading_bonus_month(sim); }
			{ const preview_clock_profile _p("start_cardinals"); preview_start_cardinals(sim); } // FUN_140db6c40
			// MERCATOR_ROLLS_FILE=<file>: comparison runs only. Lines "ruler TAG personality ..." give the rulers the personalities
			// a reference save holds, in place of Mercator's own random roll, so a comparison measures the rules rather than
			// one game's dice. Off by default.
			if(const char* rolls = std::getenv("MERCATOR_ROLLS_FILE")) {
				std::ifstream in(rolls);
				for(std::string line; std::getline(in, line);) {
					std::istringstream words(line);
					std::string kind, tag;
					words >> kind >> tag;
					// "goods PROVINCE key": the save's good for a province whose history has trade_goods = unknown, in place of
					// the start roll (preview_assign_unknown_goods).
					if(kind == "goods") {
						std::string key;
						words >> key;
						const auto id = std::atoi(tag.c_str()); // the EU4 province id (the profiles' original_id)
						const auto g = std::ranges::find_if(sim.goods_chances, [&](auto const& x) { return x.key == key; });
						if(g != sim.goods_chances.end())
							for(size_t p = 1; p < sim.province_profiles.size(); ++p)
								if(int(sim.province_profiles[p].original_id) == id) { preview_set_rolled_goods(sim, p, *g); break; }
						continue;
					}
					// "eventsource --- name": a modifier events give; comparison runs give it only where the save holds it (eventmod).
					if(kind == "eventsource") { std::string name; words >> name; sim.event_source_modifiers.insert(name); continue; }
					const auto found = sim.tag_index.find(tag);
					if(found == sim.tag_index.end()) continue;
					auto& k = sim.countries[found->second];
					// "advisor TAG type skill since female appear": the save's advisors (pools and seats) replace the
					// country's rolled pool; each joins the pool on its appear date (preview_fill_advisor_pools).
					if(kind == "advisor") {
						std::string type, since, appear;
						int skill = 1, female = 0;
						words >> type >> skill >> since >> female >> appear;
						const auto t = std::ranges::find_if(sim.advisor_types, [&](auto const& x) { return x.key == type; });
						if(t == sim.advisor_types.end()) continue;
						preview_catalog::rolled_advisor r;
						r.country = found->second;
						r.appear = preview_calendar_days(preview_history_date(appear)) - sim.start_days;
						r.a.type = type;
						r.a.category = t->category;
						r.a.skill = skill;
						r.a.female = female != 0;
						r.a.since = preview_calendar_days(preview_history_date(since)) - sim.start_days;
						r.a.name = L"-";
						if(!k.pool_from_rolls) { k.pool_from_rolls = true; k.advisor_pool.clear(); }
						sim.rolled_advisors.push_back(std::move(r));
						continue;
					}
					// "cult TAG key": the save's fetishist cult or dreamtime story (fetishist_cult); its modifiers apply from the start.
					// The AI picks one in EU4 (by ai_will_do; the pick is not traced), Mercator's plain run picks none.
					if(kind == "cult") {
						std::string key;
						words >> key;
						if(const auto cult = sim.cults.find(key); cult != sim.cults.end() && k.cult.empty()) {
							k.cult = key;
							for(auto const& [m, v] : cult->second) k.start_modifiers[m] += v;
						}
						continue;
					}
					// "hire TAG type skill date": the save's AI hired that advisor that day (preview_replay_hires).
					if(kind == "hire") {
						preview_catalog::rolled_hire r;
						std::string date;
						words >> r.type >> r.skill >> date;
						r.country = found->second;
						r.day = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						sim.rolled_hires.push_back(std::move(r));
						continue;
					}
					// "autonomy TAG province date": the save's AI lowered that province's autonomy; date is the end date of the
					// save's autonomy_decreased modifier, which lasts AUTONOMY_CHANGE_DURATION (10950 days; autonomy_change_time
					// taken as 0, inferred) from the day of the command.
					// "debase TAG": the save's AI debased its currency (preview_ai_debase; the non-embezzler path is not traced).
					// "player TAG": the save's player country; the AI's privilege grants and maintenance cuts leave it alone.
					// "mothball TAG province": a fort the save holds mothballed (preview_ai_mothball).
					if(kind == "mothball") {
						int province = 0;
						words >> province;
						for(size_t p = 1; p < sim.province_profiles.size(); ++p)
							if(int(sim.province_profiles[p].original_id) == province) { sim.rolled_mothballed.insert(uint16_t(p)); break; }
						continue;
					}
					// "eventmod TAG name date": an event's country or ruler modifier the save holds, until date (-1.1.1: none);
					// given from the start (the day it was gained is not in the save; inferred).
					if(kind == "eventmod") {
						preview_catalog::rolled_event_modifier r;
						std::string date;
						words >> r.name >> date;
						r.country = found->second;
						if(!date.empty() && date[0] != '-') r.until = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						sim.rolled_event_modifiers.push_back(std::move(r));
						continue;
					}
					// "recruit TAG province date unittype": the save's AI began that unit that day (preview_replay_recruits).
					if(kind == "recruit") {
						preview_catalog::rolled_recruit r;
						int province = 0;
						std::string date;
						words >> province >> date >> r.unit;
						r.country = found->second;
						r.day = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						for(size_t p = 1; p < sim.province_profiles.size(); ++p)
							if(int(sim.province_profiles[p].original_id) == province) { r.province = uint16_t(p); break; }
						sim.rolled_recruits.push_back(std::move(r));
						continue;
					}
					if(kind == "player") { sim.rolled_player = found->second; continue; }
					if(kind == "debase") { sim.rolled_debasers.insert(found->second); continue; }
					// "liberty TAG date value": the subject's cached liberty desire in a reference save on that date.
					if(kind == "liberty") {
						preview_catalog::rolled_liberty_point r;
						std::string date;
						words >> date >> r.value;
						r.country = found->second;
						r.day = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						sim.rolled_liberty.push_back(r);
						continue;
					}
					if(kind == "autonomy") {
						preview_catalog::rolled_autonomy r;
						int province = 0;
						std::string date;
						words >> province >> date;
						r.country = found->second;
						for(size_t p = 1; p < sim.province_profiles.size(); ++p) // the EU4 province id (original_id)
							if(int(sim.province_profiles[p].original_id) == province) { r.province = uint16_t(p); break; }
						if(!r.province) continue;
						r.day = preview_calendar_days(preview_history_date(date)) - 10950 - sim.start_days;
						sim.rolled_autonomy_cuts.push_back(r);
						continue;
					}
					// "marriage A B date": a royal marriage the save's AI formed, replayed on that date (preview_form_royal_marriage).
					if(kind == "marriage") {
						std::string other, date;
						words >> other >> date;
						const auto second = sim.tag_index.find(other);
						if(second == sim.tag_index.end()) continue;
						sim.rolled_marriages.push_back({found->second, second->second, preview_calendar_days(preview_history_date(date)) - sim.start_days});
						continue;
					}
					// "stability TAG level": the save's AI raised stability to level (a positive level the start's history does not
					// give); bought when its administrative power covers the cost.
					if(kind == "stability") { double level = 0; words >> level; sim.rolled_stability[found->second] = level; continue; }
					// "stabilityloss TAG level": the save holds a negative stability (no date: taken from the start, inferred; after a
					// replayed ruler death, which costs its own MONARCH_DEATH_STABILITY_PENALTY).
					if(kind == "stabilityloss") { double level = 0; words >> level; sim.rolled_stability_loss[found->second] = level; continue; }
					// "death TAG date adm dip mil heirless": the save's ruler died that day (a monarch entry in its history after the
					// start, not a republic's election); the new ruler gets the save's skills; heirless 1: the heir died before (the
					// new ruler is not the history's last heir). Natural ruler deaths are then drawn but not applied.
					if(kind == "death") {
						std::string date;
						preview_catalog::rolled_death r;
						int heirless = 0;
						words >> date >> r.skills[0] >> r.skills[1] >> r.skills[2] >> heirless;
						r.heirless = heirless != 0;
						r.personalities = k.ruler_personalities; // the "ruler" line (read before) holds the new ruler's
						r.country = found->second;
						r.day = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						sim.rolled_deaths.push_back(r);
						sim.replay_deaths = true;
						continue;
					}
					// "transfer A B date": a transfer of trade power (0.5) the save's AI agreed after the start (diplomacy's
					// transfer_trade_power blocks), applied from that date (preview_compute_trade).
					if(kind == "transfer") {
						std::string other, date;
						words >> other >> date;
						const auto second = sim.tag_index.find(other);
						if(second == sim.tag_index.end()) continue;
						k.transfer_trade_to = second->second;
						k.transfer_trade_day = preview_calendar_days(preview_history_date(date)) - sim.start_days;
						continue;
					}
					// "aipersonality TAG key": the save's AI personality (ai={ personality }) in place of the start draw
					// (preview_start_ai_personalities, which runs before this).
					if(kind == "aipersonality") { std::string key; words >> key; k.ai_personality = key; continue; }
					// "rival TAG OTHER date": a rival the save's AI chose (from its rival lists), from that date.
					if(kind == "rival") {
						std::string other, date;
						words >> other >> date;
						const auto second = sim.tag_index.find(other);
						if(second == sim.tag_index.end()) continue;
						k.rivals.emplace_back(second->second, preview_calendar_days(preview_history_date(date)) - sim.start_days);
						continue;
					}
					// "deity TAG key": the save's personal deity in place of the start roll (preview_start_deities).
					if(kind == "deity") { std::string key; words >> key; sim.rolled_deities[found->second] = key; continue; }
					// "option TAG event k": the AI's option for that event (the save's choice, e.g. from theocracy.1's theo_*_flag).
					if(kind == "option") {
						std::string event;
						size_t option = 0;
						words >> event >> option;
						sim.rolled_event_options[{found->second, event}] = option;
						continue;
					}
					// "agenda TAG key auto": the save's estate agenda from the diet (preview_generate_estate_agenda, summon_the_diet).
					if(kind == "agenda") {
						preview_catalog::rolled_agenda r;
						int automatic = 1;
						words >> r.key >> automatic;
						r.auto_complete = automatic != 0;
						sim.rolled_agendas[found->second] = r;
						continue;
					}
					if(kind != "ruler") continue;
					k.ruler_personalities.clear();
					for(std::string p; words >> p;) k.ruler_personalities.push_back(p);
				}
				// A save's rivals are its AIs' first picks (initialized_rivals): no country picks them again.
				if(std::ranges::any_of(sim.countries, [](auto const& k) { return !k.rivals.empty(); }))
					for(auto& k : sim.countries) k.rivals_initialized = true;
			}
			// The lucky nations, once the player (or a comparison run's save player) is known; the static modifier luck enters
			// the economy at once. EU4's setup (FUN_140773b20) runs its two monthly updates with the lucky nations known; here
			// they ran at import, so a lucky nation's pool gets what luck's recovery adds to them.
			sim.player = day_player;
			{
				std::vector<double> rate_before(sim.countries.size());
				for(size_t id = 0; id < sim.countries.size(); ++id) rate_before[id] = sim.countries[id].economy.monthly_manpower;
				preview_choose_lucky_nations(sim);
				{ const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); }
				for(size_t id = 1; id < sim.countries.size(); ++id) {
					auto& k = sim.countries[id];
					if(!k.lucky || !k.economy.known) continue;
					const auto setup = [&](double rate) {
						double pool = k.setup_manpower;
						for(int month = 0; month < 2; ++month) pool = std::max(pool, std::min(k.economy.max_manpower, pool + rate));
						return pool;
					};
					k.military.manpower = std::min(k.economy.max_manpower, k.military.manpower + setup(k.economy.monthly_manpower) - setup(rate_before[id]));
				}
			}
			// A history regency council (monarch regent = yes: "Native Council", "Vijece") of a republic or a native government
			// with no heir is a ruler by the start: the 1445 save holds a real monarch for all 143 of them (117 native clan
			// councils, 22 republics, ...), with personalities, while the 20 monarchies and tribes keep the regency. The code that
			// replaces them is not traced; their skills and age are drawn here as for a new monarch.
			for(auto& k : sim.countries) {
				if(!k.owned || !k.regency || !k.heir.empty() || !(k.gov_republic || k.gov_native)) continue;
				k.regency = false;
				k.ruler_skills = preview_generate_skills(sim, k, event_dice);
				const int years = preview_monarch_age_years(k, int(event_dice() >> 1));
				k.ruler_birth = int(sim.today) - years * 365;
				k.ruler_age = years;
				k.ruler_inauguration = int(sim.today);
			}
			{ const preview_clock_profile _p("ruler_personalities_month"); preview_ruler_personalities_month(sim, event_dice); }
			{ const preview_clock_profile _p("start_deities"); preview_start_deities(sim, preview_calendar_year(sim), event_dice); }
			{ const preview_clock_profile _p("fill_advisor_pools"); preview_fill_advisor_pools(sim, int(sim.today), event_dice); } // the start's pools
			{ const preview_clock_profile _p("start_reform_progress"); preview_start_reform_progress(sim); }
			// Two monthly prestige updates before the first day (both saves' prestige: 5 -> 4.960 two days in, 4.900 after the three
			// month ends to 1445.2.1; the setup's MonthlyUpdateSerial and one more, as the start month's booking), with the rivals'
			// power projection.
			preview_count_uncontested_cores(sim);
			for(int i = 0; i < 2; ++i) {
				preview_rival_power_projection_month(sim);
				preview_apply_power_projection_static(sim);
				for(auto& k : sim.countries) if(k.owned && k.economy.known) preview_prestige_month(k);
			}
			// EU4 books a month's income and upkeep at the start (both saves: the 1444 save's ledger holds 2x its monthly
			// tables two days in, the 1445 save's tax, production and upkeep entries 4 months after 3 month ends).
			// Here once: tax, production, gold and trade in, army, fleet, fort and state upkeep out (inferred from the
			// ledgers; the call in eu4.exe is not traced). The start's trade is twice a month's: the 1444 save's monthly table
			// two days in holds 2x Mercator's trade (5-95%: 1.80-2.17x) while its tax and production match (1.000, 1.003),
			// and the 1445 save's 83-day trade then matches (inferred: the trade update runs twice before the first booking).
			{ const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); } // with the rulers' personalities
			for(auto& k : sim.countries) { k.military.income_start = k.military.income_book; k.military.expense_start = k.military.expense_book; } // before the start bookings
			if(!std::getenv("MERCATOR_NO_START_MONTH"))
				for(unsigned id = 1; id < sim.countries.size(); ++id) {
					auto& k = sim.countries[id];
					if(!k.owned) continue;
					auto& m = k.military;
					const double trade = 2.0 * (id < sim.country_trade_income.size() ? sim.country_trade_income[id] : 0.0);
					const double land = preview_land_upkeep(sim, id), naval = preview_naval_upkeep(sim, id),
						forts = preview_fort_upkeep(sim, id), upkeep = preview_state_upkeep(sim, id, 5632.f, 0u);
					m.treasury += k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold + trade - land - naval - forts - upkeep;
					m.income_book[0] += k.economy.monthly_tax; m.income_book[1] += k.economy.monthly_production; m.income_book[3] += k.economy.monthly_gold; m.income_book[2] += trade;
					m.expense_book[6] += land; m.expense_book[7] += naval; m.expense_book[8] += forts; m.expense_book[2] += upkeep;
				}
			if(!std::getenv("MERCATOR_NO_START_MONTH")) preview_pay_overlords(sim);
			for(auto& k : sim.countries) { // the start bookings alone (the AI may already have spent today)
				auto& m = k.military;
				for(size_t i = 0; i < m.income_book.size(); ++i) m.income_start[i] = m.income_book[i] - m.income_start[i];
				for(size_t i = 0; i < m.expense_book.size(); ++i) m.expense_start[i] = m.expense_book[i] - m.expense_start[i];
				m.income_tick = m.income_book; m.expense_tick = m.expense_book;
			}
			// The start month is booked twice (the 1444 save two days in: every ledger slot holds 2x the monthly table). The
			// second booking is credited to the treasury only: the 1445 save's rolling tables (lastyearincome / expense) hold
			// both start bookings and December and January but not yet February, which Mercator's ledger holds instead, so
			// the ledger comparison stays like for like. The 1445 save: the treasury less its tables is exactly one month's
			// net more than Mercator's (median 1.000 x the last month's net, interquartile 1.000-1.000). Treasury within 1
			// ducat with the save's ruler personalities: 171 -> 257 of 665 (222 with the second booking's trade at 1x).
			if(!std::getenv("MERCATOR_NO_START_MONTH"))
				for(unsigned id = 1; id < sim.countries.size(); ++id) {
					auto& k = sim.countries[id];
					if(!k.owned) continue;
					const double trade = 2.0 * (id < sim.country_trade_income.size() ? sim.country_trade_income[id] : 0.0);
					k.military.treasury += k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold + trade - preview_land_upkeep(sim, id) -
						preview_naval_upkeep(sim, id) - preview_fort_upkeep(sim, id) - preview_state_upkeep(sim, id, 5632.f, 0u);
				}
			// After both start bookings: the 1445 save's mothballing countries pay full fort upkeep in both (their 3.0 over the
			// two start bookings, December and January is 1 + 1 + 0.5 + 0.5 a fort), half from December.
			preview_ai_mothball(sim, day_player);
			// eu4.exe fires on_startup as the game leaves the lobby (ingamelobby.cpp FUN_140843680) for each country of the
			// gamestate's list at +0x1d08 in country order. That list (FUN_14075f110) holds the countries with provinces and
			// three special tags (the ones the disaster update also skips: REB, PIR, NAT by their place in country_tags,
			// inferred) plus countries with +0xd28 set (not identified). REB comes first, so it takes a fire_only_once
			// startup event whose trigger holds for any country (Anbennar's centaur.3, Harbor #440).
			// The setup's monthly updates (FUN_140773b20 runs two) have computed liberty desire by then: startup scripts read it
			// (Anbennar's Rahen subjects export it, Harbor #489).
			preview_update_liberty_desire(sim);
			for(unsigned id = 1; id < sim.countries.size(); ++id)
				if(sim.countries[id].owned || preview_special_startup_tag(sim.countries[id].tag)) {
					const preview_clock_profile _p("fire_on_action");
					preview_fire_on_action(sim, "on_startup", id, &event_dice);
				}
		}
		// A player's event left unanswered for NGui.AUTO_SELECT_EVENT_MONTHS is answered with its first option (eu4.exe).
		if(preview_auto_select_events(sim, sim_date.to_ymd(state.start_date).year)) day_effects.invalidate = true;
		{ const preview_clock_profile _p("run_ai_events"); preview_run_ai_events(sim, sim_date.to_ymd(state.start_date).year, event_dice); } // the AI's events that are due
		if(!sim.pending_cessions.empty()) {
			for(auto const& [p, to] : sim.pending_cessions) simulate_ownership(p, to, to);
			sim.pending_cessions.clear();
			{ const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); }
		}
		{ const preview_clock_profile _p("ai_reforms"); preview_ai_reforms(sim, sim_date.to_ymd(state.start_date).year, event_dice); } // the AI enacts reforms
		// The AI spends monarch power on technology and development (eu4_preview_ai_spending.hpp), each country on its
		// 15-day slot (country index mod 15 = day mod 15, FUN_1400b0fa0). MERCATOR_NO_AI_SPENDING turns it off.
		if(static const bool no_ai_spending = std::getenv("MERCATOR_NO_AI_SPENDING") != nullptr; !no_ai_spending) {
			const preview_clock_profile _p("ai_spend_power");
			const int year = sim_date.to_ymd(state.start_date).year;
			const unsigned player_id = day_player;
			bool spent = false;
			for(unsigned id = 1; id < sim.countries.size(); ++id)
				if(!preview_human(sim, id, player_id) && int64_t(id % 15) == int64_t(sim.today % 15))
					spent |= preview_ai_spend_power(sim, id, year, ai_spend_dice);
			// Earlier in the same daily pass (FUN_1400b0fa0 at 0x1400b2135), every day: raising the government rank whenever
			// FUN_1403167b0 allows it (the command adds the prestige; rank modifiers change, so the economy is aggregated).
			for(unsigned id = 1; id < sim.countries.size(); ++id)
				if(!preview_human(sim, id, player_id) && sim.countries[id].owned && preview_upgrade_rank(sim, id)) {
					spent = true;
					if(std::getenv("MERCATOR_AI_SPEND_DEBUG")) std::fprintf(stderr, "ai spend %s rank -> %u\n", sim.countries[id].tag.c_str(), sim.countries[id].rank);
				}
			// Earlier in the same daily pass, every day: making a state of a territory (FUN_1400a63c0); a new state drops the
			// territory autonomy floor, so the economy is aggregated again.
			{ const preview_clock_profile _p2("ai_make_states"); spent |= preview_ai_make_states(sim, player_id); }
			// Later in the same daily pass, every day: the idea-group choice (FUN_14009dcf0) for a free slot.
			for(unsigned id = 1; id < sim.countries.size(); ++id)
				if(!preview_human(sim, id, player_id)) preview_ai_choose_idea_group(sim, id, year, ai_spend_dice);
			// Later in the same daily pass, every day: the parliament debate choice (FUN_1400a7710, eu4_preview_parliament.hpp).
			// Its draws come from a generator seeded by the day and country, so the other dice keep their sequences and a
			// restored campaign (campaign_dice) draws the same.
			{
				const preview_clock_profile _p2("ai_parliament");
				static const unsigned parliament_seed = preview_dice_seed("MERCATOR_AI_PARLIAMENT_SEED", 8u);
				for(unsigned id = 1; id < sim.countries.size(); ++id) {
					if(preview_human(sim, id, player_id) || !preview_parliament_ai_due(sim, id)) continue;
					std::mt19937 parliament_dice{uint32_t(sim.today) * 2654435761u ^ id * 40503u ^ parliament_seed};
					if(preview_parliament_ai_day(sim, id, parliament_dice) && std::getenv("MERCATOR_AI_SPEND_DEBUG"))
						std::fprintf(stderr, "ai parliament %s debates %s\n", sim.countries[id].tag.c_str(), sim.parliaments[id].issue.c_str());
				}
			}
			// The AI's assaults (FUN_140156a10, eu4_preview_military_sim.hpp): the army AI runs daily at war (FUN_1400ea250).
			{
				const preview_clock_profile _p2("ai_assaults");
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(!preview_human(sim, id, player_id)) preview_ai_assaults(sim, id);
			}
			// The AI building spender (eu4_preview_ai_buildings.hpp, FUN_140119320), every day on its schedule.
			if(static const bool no_ai_buildings = std::getenv("MERCATOR_NO_AI_BUILDINGS") != nullptr; !no_ai_buildings)
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(!preview_human(sim, id, player_id)) preview_ai_buildings_day(sim, id, year, ai_build_dice);
			if(spent) preview_aggregate_economy(sim);
		}
		// The AI's diplomacy ticks of the day (eu4_preview_ai_threat.hpp preview_ai_diplomacy_schedule), for the alliance
		// offers and the war decisions below.
		preview_ai_diplomacy_schedule(sim, day_player, ai_war_dice);
		// The AI offers and accepts alliances (eu4_preview_ai_alliances.hpp, FUN_1405132b0 / FUN_14039d260);
		// MERCATOR_NO_AI_ALLIANCES turns it off.
		if(static const bool no_ai_alliances = std::getenv("MERCATOR_NO_AI_ALLIANCES") != nullptr; !no_ai_alliances)
			{ const preview_clock_profile _p("ai_alliance_day"); preview_ai_alliance_day(sim, day_player, map_size_texels(), ai_alliance_dice, ai_rival_dice); }
		// The AI declares wars (eu4_preview_ai_threat.hpp preview_ai_war_day); MERCATOR_NO_AI_WARS turns it off.
		if(static const bool no_ai_wars = std::getenv("MERCATOR_NO_AI_WARS") != nullptr; !no_ai_wars)
			{ const preview_clock_profile _p("ai_war_day"); preview_ai_war_day(sim, day_player, map_size_texels(), ai_war_dice); }
		// The AI makes peace (eu4_preview_ai_threat.hpp preview_ai_peace_day); truces end like the player's (calendar months).
		if(static const bool no_ai_wars = std::getenv("MERCATOR_NO_AI_WARS") != nullptr; !no_ai_wars) {
			const preview_clock_profile _p("ai_peace_day");
			const auto owners_before = sim.owners, controllers_before = sim.controllers;
			const auto changed = preview_ai_peace_day(sim, day_player, ai_war_dice, [&](int months) {
				auto ymd = sim_date.to_ymd(state.start_date);
				const int total = int(ymd.month) - 1 + months;
				ymd.year = uint16_t(ymd.year + total / 12);
				ymd.month = uint16_t(total % 12 + 1);
				return preview_day(sys::date(ymd, state.start_date).value);
			});
			// set_province_ownership redraws and recounts only from the former values, so they are put back first.
			{
				const preview_clock_profile _a("ai_peace_day: apply");
				for(const auto p : changed) {
					const unsigned owner = sim.owners[p], controller = sim.controllers[p];
					sim.owners[p] = owners_before[p]; sim.controllers[p] = controllers_before[p];
					simulate_ownership(p, owner, controller, true);
				}
			}
			if(!changed.empty()) { const preview_clock_profile _a("ai_peace_day: aggregate"); preview_aggregate_economy(sim); }
		}
		{ const preview_clock_profile _p("missionaries_day"); preview_missionaries_day(sim); } // conversion progress
		{ const preview_clock_profile _p("life_and_death_day"); preview_life_and_death_day(sim, event_dice); } // rulers and heirs die, heirs are born
		// The value-scaled statics (legitimacy, devotion, army tradition ...) follow their values daily (inferred: the 1445
		// save's unrest reflects the current legitimacy, where a monthly refresh before the month's changes lagged a month).
		{ const preview_clock_profile _p("apply_level_modifiers"); preview_apply_level_modifiers(sim); }
		if(const auto ymd = sim_date.to_ymd(state.start_date); ymd.month == 1 && ymd.day == 1)
		{
			{ const preview_clock_profile _p("opinion_year_tick"); preview_opinion_year_tick(sim); } // yearly opinion decay at the year tick
			{ const preview_clock_profile _p("power_projection_year_tick"); preview_power_projection_year_tick(sim); }
			{ const preview_clock_profile _p("republican_tradition_year"); preview_republican_tradition_year(sim); } // FUN_1402f7e90
			{ const preview_clock_profile _p("patriarch_year"); preview_patriarch_year(sim); } // patriarch authority
			{ const preview_clock_profile _p("cardinals_year"); preview_cardinals_year(sim, event_dice); } // FUN_140db5a40 / FUN_140db5bf0
			{ const preview_clock_profile _p("reform_desire_year"); preview_reform_desire_year(sim); }
			// MERCATOR_MEM_DEBUG: once a year, the sizes of the containers that can grow during a campaign.
			if(static const bool mem_debug = std::getenv("MERCATOR_MEM_DEBUG") != nullptr; mem_debug) {
				auto const& c = sim;
				size_t units = 0, paths = 0, empty_armies = 0;
				for(auto const& a : c.armies) { units += a.units.size(); paths += a.path.size(); empty_armies += a.units.empty(); }
				std::fprintf(stderr, "mem year %d armies %zu empty %zu units %zu paths %zu wars %zu truces %zu battles %zu sieges %zu recruitments %zu constructions %zu "
					"pending_events %zu ai_events %zu decisions_taken %zu fired_once %zu diplomatic_actions %zu rolled_advisors %zu rolled_hires %zu rolled_recruits %zu "
					"rolled_autonomy %zu rolled_liberty %zu rolled_event_modifiers %zu rolled_marriages %zu rolled_deaths %zu rolled_event_options %zu investments %zu "
					"colonies %zu fabrications %zu fabricated %zu missionaries %zu trade_modifiers %zu documents %zu global_flags %zu event_targets %zu on_actions_fired %zu",
					(c.start_days + int(c.today)) / 365, c.armies.size(), empty_armies, units, paths, c.wars.size(), c.truces.size(), c.battles.size(), c.sieges.size(),
					c.recruitments.size(), c.constructions.size(), c.pending_events.size(), c.ai_events.size(), c.decisions_taken.size(), c.fired_once.size(),
					c.diplomatic_actions.size(), c.rolled_advisors.size(), c.rolled_hires.size(), c.rolled_recruits.size(), c.rolled_autonomy_cuts.size(),
					c.rolled_liberty.size(), c.rolled_event_modifiers.size(), c.rolled_marriages.size(), c.rolled_deaths.size(), c.rolled_event_options.size(),
					c.investments_made.size(), c.colonies.size(), c.fabrications.size(), c.fabricated_claims.size(), c.missionaries.size(), c.trade_modifiers.size(),
					c.event_documents.size(), c.global_flags.size(), c.event_targets.size(), c.on_actions_fired.size());
				size_t opinions = 0, cbs = 0, timed = 0, flags = 0, flag_dates = 0, history = 0, loans = 0, monarchs = 0, uses = 0, favors = 0, coring = 0,
					advisors = 0, influence = 0, scored = 0, wanted = 0, modifiers = 0, scale = 0, names = 0, cooldowns = 0, antagonism = 0;
				for(auto const& k : c.countries) {
					opinions += k.opinions.size(); cbs += k.casus_belli.size(); timed += k.timed_modifiers.size(); flags += k.flags.size();
					flag_dates += k.flag_dates.size(); history += k.history_effects.size(); loans += k.military.loans.size(); monarchs += k.monarch_names.size();
					uses += k.ai_action_uses.size(); favors += k.favor_relations.size(); coring += k.coring.size(); advisors += k.advisor_pool.size();
					influence += k.estate_influence_modifiers.size(); scored += k.ai_scored.size(); wanted += k.ai_wanted.size(); modifiers += k.start_modifiers.size();
					scale += k.static_scale_applied.size(); names += k.army_names.size() + k.fleet_names.size(); cooldowns += k.diplomat_cooldowns.size();
					antagonism += k.ai_antagonism.size();
				}
				{
					// The C++ heap (the process heaps' committed bytes) against all private memory, which also holds GPU driver allocations.
					HANDLE heaps[64];
					const DWORD heap_count = GetProcessHeaps(64, heaps);
					size_t committed = 0, allocated = 0;
					for(DWORD h = 0; h < heap_count && h < 64; ++h) {
						HEAP_SUMMARY summary{};
						summary.cb = sizeof(summary);
						if(HeapSummary(heaps[h], 0, &summary)) { committed += summary.cbCommitted; allocated += summary.cbAllocated; }
					}
					PROCESS_MEMORY_COUNTERS_EX counters{};
					K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
					// Committed private regions by size: 64 KB, 1 MB, 16 MB and larger.
					size_t region_count[4]{}, region_mb[4]{};
					MEMORY_BASIC_INFORMATION info{};
					for(auto at = static_cast<char const*>(nullptr); VirtualQuery(at, &info, sizeof(info)) == sizeof(info); at = static_cast<char const*>(info.BaseAddress) + info.RegionSize) {
						if(info.State == MEM_COMMIT && info.Type == MEM_PRIVATE) {
							const int bucket = info.RegionSize < (64u << 10) ? 0 : info.RegionSize < (1u << 20) ? 1 : info.RegionSize < (16u << 20) ? 2 : 3;
							++region_count[bucket]; region_mb[bucket] += info.RegionSize;
						}
						if(static_cast<char const*>(info.BaseAddress) + info.RegionSize <= at) break;
					}
					std::fprintf(stderr, " | regions <64k %zu/%zumb <1m %zu/%zumb <16m %zu/%zumb big %zu/%zumb", region_count[0], region_mb[0] >> 20, region_count[1], region_mb[1] >> 20,
						region_count[2], region_mb[2] >> 20, region_count[3], region_mb[3] >> 20);
					std::fprintf(stderr, " | heaps %lu heap_mb %zu allocated_mb %zu private_mb %zu", heap_count, committed >> 20, allocated >> 20, size_t(counters.PrivateUsage) >> 20);
				}
				std::fprintf(stderr, " | countries %zu opinions %zu cbs %zu timed %zu flags %zu flag_dates %zu history %zu loans %zu monarchs %zu uses %zu favors %zu coring %zu "
					"advisors %zu influence %zu scored %zu wanted %zu modifiers %zu scale %zu names %zu cooldowns %zu antagonism %zu\n", c.countries.size(), opinions, cbs, timed,
					flags, flag_dates, history, loans, monarchs, uses, favors, coring, advisors, influence, scored, wanted, modifiers, scale, names, cooldowns, antagonism);
			}
		}
		if(const auto ymd = sim_date.to_ymd(state.start_date); ymd.month == 1 && ymd.day == 1)
			{ const preview_clock_profile _p("institutions_year"); preview_institutions_year(sim, event_dice); } // institutions spawn at the year tick
		{ const preview_clock_profile _p("war_direction"); preview_war_direction_day(sim); } // FUN_140d91a10
		{ const preview_clock_profile _p("expire_province_modifiers"); preview_expire_province_modifiers(sim, preview_day(sim_date.value)); } // timed province modifiers run out
		for(auto& entry : sim.countries) // timed estate influence modifiers run out
			std::erase_if(entry.estate_influence_modifiers, [&](auto const& m) { return m.until && m.until <= sim_date.value; });
		sim.player = day_player;
		if(sim_date.to_ymd(state.start_date).day == 1) {
			// Economies from the provinces owned and controlled now (occupied provinces pay their owner no tax).
			{ const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); }
			{ const preview_clock_profile _p("rival_power_projection"); preview_rival_power_projection_month(sim); preview_apply_power_projection_static(sim); }
			{ const preview_clock_profile _p("advance_military_month"); preview_advance_military_month(sim); }
			{ const preview_clock_profile _p("tick_war_goals"); preview_tick_war_goals(sim); }
			// Diplomats improving relations add their monthly gain (eu4_preview_ai_alliances.hpp, FUN_140a73ec0).
			{ const preview_clock_profile _p("improve_relations_month"); preview_improve_relations_month(sim); }
			// Spy networks grow where diplomats build them and decay elsewhere (eu4_preview_spy_networks.hpp).
			{ const preview_clock_profile _p("spy_networks_month"); preview_spy_networks_month(sim); }
			// The AI annexes subjects diplomatically (eu4_preview_ai_annex.hpp, the annexation action FUN_140a716d0 / FUN_140a71f30);
			// MERCATOR_NO_AI_ANNEX turns it off.
			// Colonisation (eu4_preview_colonies.hpp); MERCATOR_NO_AI_COLONIES turns it off.
			if(static const bool no_ai_colonies = std::getenv("MERCATOR_NO_AI_COLONIES") != nullptr; !no_ai_colonies) {
				const preview_clock_profile _p("ai_colonies_month");
				const auto owners_before = sim.owners, controllers_before = sim.controllers;
				auto changed = preview_ai_colonies_month(sim, day_player, map_size_texels(), colony_dice);
				for(const auto p : preview_colonial_nations_month(sim)) changed.push_back(p);
				for(const auto p : changed) {
					const unsigned owner = sim.owners[p], controller = sim.controllers[p];
					sim.owners[p] = owners_before[p]; sim.controllers[p] = controllers_before[p];
					simulate_ownership(p, owner, controller);
				}
				if(!changed.empty()) preview_aggregate_economy(sim);
			}
			if(static const bool no_ai_annex = std::getenv("MERCATOR_NO_AI_ANNEX") != nullptr; !no_ai_annex) {
				const preview_clock_profile _p("ai_annex_month");
				const auto owners_before = sim.owners, controllers_before = sim.controllers;
				const auto changed = preview_ai_annex_month(sim, day_player);
				for(const auto p : changed) {
					const unsigned owner = sim.owners[p], controller = sim.controllers[p];
					sim.owners[p] = owners_before[p]; sim.controllers[p] = controllers_before[p];
					simulate_ownership(p, owner, controller);
				}
				if(!changed.empty()) preview_aggregate_economy(sim);
			}
			{ const preview_clock_profile _p("favors_month"); preview_favors_month(sim, day_player); }
			{
				// The AI embraces institutions (eu4_preview_ai_institutions.hpp, FUN_14009d370 from the monthly update).
				const preview_clock_profile _p("ai_embrace_month");
				const unsigned player = day_player;
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(!preview_human(sim, id, player) && id != sim.rolled_player) preview_ai_embrace_month(sim, id, &event_dice);
			}
			if(static const bool no_ai_claims = std::getenv("MERCATOR_NO_AI_CLAIMS") != nullptr; !no_ai_claims) {
				const preview_clock_profile _p("ai_fabricate_month");
				preview_ai_fabricate_month(sim, day_player);
			}
			// Trade: each country's monthly income from its home node (eu4_preview_trade.hpp).
			{ const preview_clock_profile _p("refresh_trade"); preview_refresh_trade(sim); }
			for(size_t c = 1; c < sim.countries.size() && c < sim.country_trade_income.size(); ++c)
			{ sim.countries[c].military.treasury += sim.country_trade_income[c]; sim.countries[c].military.income_book[2] += sim.country_trade_income[c]; }
			{ const preview_clock_profile _p("advance_loans"); preview_advance_loans(sim); } // interest, loans due, loans for a negative treasury
			if(preview_advance_coring(sim)) { const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); } // cores finished: less overextension
			if(preview_advance_construction(sim)) { const preview_clock_profile _p("aggregate_economy"); preview_aggregate_economy(sim); } // buildings finished
			{ const preview_clock_profile _p("pay_advisors"); preview_pay_advisors(sim, sim_date.to_ymd(state.start_date).year); } // advisor salaries
			{ const preview_clock_profile _p("advisors_month"); preview_advisors_month(sim, int(sim.today), event_dice); } // advisors die
			{ const preview_clock_profile _p("fill_advisor_pools"); preview_fill_advisor_pools(sim, int(sim.today), event_dice); } // new advisors appear
			{ const preview_clock_profile _p("advance_ai"); preview_advance_ai(sim, day_player, map_size_texels()); }
			{ const preview_clock_profile _p("institutions_month"); preview_institutions_month(sim); } // institution presence grows in provinces
			{ const preview_clock_profile _p("update_blockades"); preview_update_blockades(sim); } // ports blockaded by hostile fleets
			{ const preview_clock_profile _p("trade_companies_month"); preview_trade_companies_month(sim); } // strong companies, trade company bonus
			{ const preview_clock_profile _p("missionaries_month"); preview_missionaries_month(sim); } // missionary maintenance
			{ const preview_clock_profile _p("ai_mothball"); preview_ai_mothball(sim, day_player); }
			{ const preview_clock_profile _p("ai_missionaries"); preview_ai_missionaries(sim, day_player); }
			{ const preview_clock_profile _p("devastation_month"); preview_devastation_month(sim); } // devastation from occupation, sieges and blockades
			{ const preview_clock_profile _p("prosperity_month"); preview_prosperity_month(sim, event_dice); } // states' prosperity (FUN_140abbf00)
			{ const preview_clock_profile _p("revanchism_month"); preview_revanchism_month(sim); }
			{ const preview_clock_profile _p("parliament_month"); preview_parliament_month(sim, event_dice); } // debates end and resolve
			{ const preview_clock_profile _p("neighbor_tech_month"); preview_neighbor_tech_month(sim); } // the neighbour technology bonus
			{ const preview_clock_profile _p("corruption_month"); preview_corruption_month(sim); } // yearly_corruption / 12, its static modifier
			{ const preview_clock_profile _p("government_values_month"); preview_government_values_month(sim); } // legitimacy, horde unity; prestige and marriage modifiers
			{ const preview_clock_profile _p("sync_estate_modifiers"); preview_sync_estate_modifiers(sim); } // estates' country modifiers by loyalty and influence
			{ const preview_clock_profile _p("absolutism_month"); preview_absolutism_month(sim); }
			{ const preview_clock_profile _p("ruler_personalities_month"); preview_ruler_personalities_month(sim, event_dice); } // FUN_140312c50
			{ const preview_clock_profile _p("triggered_modifiers_month"); preview_triggered_modifiers_month(sim); } // province triggered modifiers' values
			{ const preview_clock_profile _p("disasters_month"); preview_disasters_month(sim, &event_dice); } // FUN_1403e0c30
			{ const preview_clock_profile _p("revolts_month"); preview_revolts_month(sim, event_dice); } // rebel factions' provinces and progress
			{ const preview_clock_profile _p("rank_great_powers"); preview_rank_great_powers(sim); } // FUN_1407cdf50
			{ const preview_clock_profile _p("trading_bonus_month"); preview_trading_bonus_month(sim); } // an approximation
			{ const preview_clock_profile _p("ages_month"); preview_ages_month(sim, sim_date.to_ymd(state.start_date).year, &event_dice); } // progress towards the next age
			{ const preview_clock_profile _p("base_unrest_month"); preview_base_unrest_month(sim); } // add_unrest's base unrest decays
			{ const preview_clock_profile _p("gov_powers_month"); preview_gov_powers_month(sim); } // government mechanic powers and their scaled modifiers
			{ const preview_clock_profile _p("imperial_authority_tick"); preview_imperial_authority_tick(sim); } // the HRE's imperial authority
			{ const preview_clock_profile _p("loot_month"); preview_loot_month(sim, int(sim.today)); } // hostile armies loot
			{ const preview_clock_profile _p("war_exhaustion_month"); preview_war_exhaustion_month(sim); }
			{ const preview_clock_profile _p("autonomy_month"); preview_autonomy_month(sim); } // autonomy falls by global_autonomy and peace's -0.1
			preview_celestial_month(sim); // the Mandate's yearly change, a twelfth
			{ const preview_clock_profile _p("reform_progress_monthly"); preview_reform_progress_monthly(sim); }
			{ const preview_clock_profile _p("splendor_month"); preview_splendor_month(sim); } // ages' splendor
			// The on_actions pulses for every country (eu4_preview_events.hpp). The player's events go to the event
			// window; other countries' are chosen by the AI (preview_run_ai_events).
			{
				const int year = sim_date.to_ymd(state.start_date).year;
				day_effects.event_year = year;
				++event_months;
				for(unsigned id = 1; id < sim.countries.size(); ++id)
					if(sim.countries[id].owned) { const preview_clock_profile _p("run_pulses"); preview_run_pulses(sim, id, event_months, year, event_dice); }
			}
			// The rolling ledger: the table at the end of the tick before last is the closed one (military_values::income_closed).
			for(auto& k : sim.countries) {
				auto& m = k.military;
				m.income_closed = m.income_tick; m.income_tick = m.income_book;
				m.expense_closed = m.expense_tick; m.expense_tick = m.expense_book;
			}
		}
		return true;
	}
	// The next day, or false at the end of the module's period. On the interface thread this is the module's own day
	// advance with its tick hooks; the simulation thread is only started without hooks (start_sim_worker).
	bool advance_sim_date() {
		if(!sim_threaded) {
			state.current_date = sim_date;
			if(!advance_module_day(state)) return false;
			sim_date = state.current_date;
			return true;
		}
		const auto next = sim_date + 1;
		if(!sys::is_playable_date(next, state.start_date, state.end_date)) return false;
		sim_date = next;
		return true;
	}
	// Days on the interface thread at the clock's pace (tests, headless runs, MERCATOR_SIM_THREAD=0).
	void update_calendar(preview_clock::duration delta) {
		if(sim_threaded) throw std::logic_error("update_calendar while the simulation thread runs the days");
		if(clock.update(delta, [&]() {
			sim_date = state.current_date;
			sim_player = authoritative_player();
			if(sim_stop_reached()) return false;
			const bool advanced = simulate_day();
			state.current_date = sim_date;
			return advanced;
		})) {
			apply_day_effects();
			update_label();
		}
	}
	// What a day asks of the interface, applied on its thread after the day (apply_day_effects).
	struct preview_day_effects { bool invalidate = false; int event_year = 0; };
	preview_day_effects day_effects;
	void apply_day_effects() {
		apply_ownership_views();
		// The religion mode follows conversions and conquests (refresh_religion_palette, religion_stripe).
		if(map_mode == preview_map_mode::religions && hwnd && !data.synthetic) {
			refresh_religion_palette();
			state.map_state.map_data.gen_prov_color_texture(palette, data.catalog.palettes[unsigned(map_mode) - 2]);
			refresh_stripes();
		}
		if(day_effects.event_year) frontend.event_year = day_effects.event_year;
		if(day_effects.invalidate) frontend.invalidate();
		day_effects = {};
		refresh_alerts();
		refresh_state_sounds();
		// A popup whose type pauses ("Popup and Pause", messagetypes.txt pausepopup) stops the clock.
		if(data.catalog.pause_popups != seen_pause_popups) {
			seen_pause_popups = data.catalog.pause_popups;
			clock.pause(true);
		}
	}
	uint32_t seen_pause_popups = 0;
	// The sounds EU4 plays when the player's state changes (preview_state_sound, eu4_preview_events.hpp).
	preview_state_sound_memory state_sounds;
	std::string last_state_sound; // the last sound refresh_state_sounds chose (the declare study reports it)
	void refresh_state_sounds() {
		if(!frontend.active || data.synthetic) return;
		const auto sound = preview_state_sound(data.catalog, unsigned(frontend.playing_country()), state_sounds);
		if(sound.empty()) return;
		last_state_sound = sound;
		if(preview_ui_trace()) std::fprintf(stderr, "ui sound %s\n", sound.c_str());
		play_named_sound(sound);
	}
	// The player's alerts (eu4_preview_alerts.hpp) from the published state: new ones drop in with the category's
	// sound (common/alerts.txt, new_alert), lapsed ones leave and the rest slide along.
	unsigned alerts_player = 0; // the country the alerts were last worked out for (a new campaign refreshes them)
	void refresh_alerts() {
		if(!frontend.active || data.synthetic) return;
		const auto player = frontend.playing_country();
		std::vector<unsigned> active;
		auto const& catalog = data.catalog;
		if(player && player < catalog.countries.size()) {
			const int today = int(catalog.today);
			active = preview_player_alerts(catalog, unsigned(player), int((catalog.start_days + today) / 365), today);
			frontend.alert_bindings[42] = {{L"$NUM$", std::to_wstring(catalog.defines.get_int("NDiplomacy.NUM_POSSIBLE_RIVALS", 3))}};
			// ALERT_DISASTER_ENTRY per looming disaster: name, progress and its monthly change.
			std::wstring looming;
			for(const auto& [k, change] : preview_looming_disasters(catalog, unsigned(player))) {
				auto entry = frontend.text_for("ALERT_DISASTER_ENTRY");
				const auto cut = entry.find(L"\n");
				if(cut != entry.npos) entry.resize(cut); // the REASON lines are not built
				const auto fixed = [](double v, bool sign) { wchar_t b[32]; std::swprintf(b, 32, sign ? L"%+.2f" : L"%.1f", v); return std::wstring(b); };
				const std::array<std::pair<std::wstring, std::wstring>, 3> parts{{{L"$NAME$", frontend.text_for(catalog.disasters[k].key)},
					{L"$CURR$", fixed(catalog.countries[player].disaster_progress[k] / 1000.0, false)}, {L"$CHANGE$", fixed(change / 1000.0, true)}}};
				for(auto const& [mark, words] : parts) if(const auto at = entry.find(mark); at != entry.npos) entry.replace(at, mark.size(), words);
				looming += (looming.empty() ? L"" : L"\n") + entry;
			}
			frontend.alert_bindings[14] = {{L"$LIST$", looming}};
			std::wstring list;
			for(const auto k : preview_disputed_successions(catalog, unsigned(player))) list += (list.empty() ? L"" : L"\n") + catalog.countries[k].name;
			frontend.alert_bindings[15] = {{L"$LIST$", list}};
		}
		static const bool trace = std::getenv("MERCATOR_TRACE_ALERTS") != nullptr;
		if(trace) {
			std::fprintf(stderr, "alerts player=%u:", unsigned(player));
			for(const auto id : active) std::fprintf(stderr, " %u", id);
			std::fprintf(stderr, "\n");
		}
		const auto added = frontend.set_alerts(active, catalog.alert_categories);
		if(!added.empty()) {
			play_named_sound(catalog.alert_sounds[std::min<size_t>(catalog.alert_categories[added.front()], 2)]);
			frontend.invalidate();
		}
	}

	// The simulation thread (Mercator's threading, not an EU4 rule; MERCATOR_SIM_THREAD=0 keeps the days on the
	// interface thread). It owns the authoritative catalog, worker_catalog, and runs simulate_day at the clock's pace;
	// the interface draws data.catalog, a snapshot published between days (publish_snapshot, world_preview_snapshot.hpp).
	// Whatever the interface does that may change the game (a click, a key, a menu command) runs as a transaction
	// between two days (sim_transaction): the authoritative state is swapped in for it, so player commands apply to it
	// at a day boundary, in the order given, exactly as when the days ran on the interface thread. The days themselves
	// are the same function either way, so a seed and the same commands on the same days give the same game.
	struct preview_sim_worker {
		std::thread thread;
		std::mutex mutex;
		std::condition_variable wake;
		std::atomic<bool> ui_waiting{false}; // the interface wants the lock: the simulation stops at the next day boundary
		std::atomic<uint64_t> serial{0};     // days run (and other changes to publish)
		// Guarded by mutex.
		bool quit = false, running = false, ended = false, reschedule = false;
		unsigned speed = 1;
		std::exception_ptr failure;
	};
	preview_sim_worker sim_worker;
	preview_catalog worker_catalog;
	preview_catalog* sim_target = &data.catalog; // the catalog simulate_day and simulate_ownership change
	bool sim_threaded = false;
	bool in_sim_transaction = false;
	sys::date sim_date;
	unsigned sim_player = 0;
	// A secondary local seat (MERCATOR_LOCAL_SEAT=TAG, multiplayer clients): the interface views and commands that country
	// while the simulation's authoritative player stays the primary chosen at campaign start (primary_seat). 0: no seat,
	// the interface's country is the player.
	unsigned primary_seat = 0;
	unsigned authoritative_player() const { return primary_seat ? primary_seat : unsigned(frontend.playing_country()); }
	uint64_t published_serial = 0;
	std::chrono::steady_clock::time_point last_publish{};
	// At speed 5 the snapshot is published at most this often, so the simulation does not wait on every frame.
	static constexpr std::chrono::milliseconds fast_publish_interval{100};
	// The day the clock stops at (MERCATOR_FRAME_PROFILE_UNTIL_DAY), so runs on either thread end on the same date; -1: none.
	int sim_stop_day = -1;
	bool sim_stop_reached() const { return sim_stop_day >= 0 && int(sim_date.value) >= sim_stop_day; }
	preview_catalog& sim_catalog() { return *sim_target; }

	bool start_sim_worker() {
		if(sim_threaded) return true;
		// Tick hooks run with sys::state, whose date is the interface's: with hooks the days stay on this thread.
		if(state.tick_hooks.size(extension::tick_phase::before_update) || state.tick_hooks.size(extension::tick_phase::after_update))
			return false;
		apply_day_effects();
		worker_catalog = data.catalog;
		sim_target = &worker_catalog;
		sim_date = state.current_date;
		sim_player = authoritative_player();
		sim_worker.running = clock.running;
		sim_worker.speed = clock.speed;
		sim_worker.reschedule = true;
		published_serial = sim_worker.serial;
		sim_threaded = true;
		boundaries.async_strips = true; // the border strips are rebuilt off this thread too (preview_boundaries::flush_strips)
		sim_worker.thread = std::thread([this] { sim_thread_main(); });
		return true;
	}
	void stop_sim_worker() {
		if(!sim_threaded) return;
		// At speed 5 the simulation keeps the lock from day to day and lets it go only when asked (ui_waiting).
		sim_worker.ui_waiting = true;
		{
			std::lock_guard lock(sim_worker.mutex);
			sim_worker.quit = true;
		}
		sim_worker.wake.notify_all();
		sim_worker.thread.join();
		// The authoritative state becomes the interface's again.
		preview_catalog_publish(data.catalog, worker_catalog);
		state.current_date = sim_date;
		sim_target = &data.catalog;
		sim_threaded = false;
		boundaries.async_strips = false;
		boundaries.collect_strips(true);
		worker_catalog = preview_catalog{};
		apply_day_effects();
	}
	void sim_thread_main() {
		using steady = std::chrono::steady_clock;
		std::unique_lock lock(sim_worker.mutex);
		auto due = steady::now();
		const auto period = [&] { return std::chrono::microseconds(preview_clock::periods.at(std::min(sim_worker.speed, preview_clock::max_speed - 1) - 1)); };
		while(!sim_worker.quit) {
			if(sim_worker.ui_waiting || !sim_worker.running) {
				sim_worker.wake.wait(lock, [&] { return sim_worker.quit || (!sim_worker.ui_waiting && sim_worker.running); });
				continue;
			}
			const bool fast = sim_worker.speed >= preview_clock::max_speed;
			// A change of speed or an unpause starts the period afresh (preview_clock::set_speed, pause).
			if(sim_worker.reschedule) {
				sim_worker.reschedule = false;
				due = steady::now() + (fast ? steady::duration::zero() : steady::duration(period()));
			}
			if(!fast && steady::now() < due) {
				sim_worker.wake.wait_until(lock, due, [&] { return sim_worker.quit || sim_worker.ui_waiting || !sim_worker.running || sim_worker.reschedule; });
				continue;
			}
			const auto began = steady::now();
			bool advanced = false;
			if(sim_stop_reached()) {
				sim_worker.running = false;
				sim_worker.ended = true;
				sim_worker.serial.fetch_add(1);
				continue;
			}
			try {
				advanced = simulate_day();
			} catch(...) {
				sim_worker.failure = std::current_exception();
			}
			if(!advanced) {
				sim_worker.running = false;
				sim_worker.ended = true;
			}
			sim_worker.serial.fetch_add(1);
			// Speeds 1–4: one day per period, a late day not caught up (preview_clock::update).
			if(!fast) due = std::max(due + period(), began);
		}
	}
	// Called with the lock held: the interface's catalog and date become the simulation's.
	void publish_snapshot() {
		{
			const preview_clock_profile _p("~publish snapshot");
			preview_catalog_publish(data.catalog, worker_catalog);
		}
		state.current_date = sim_date;
		published_serial = sim_worker.serial;
		last_publish = std::chrono::steady_clock::now();
		if(sim_worker.ended) {
			sim_worker.ended = false;
			clock.pause(true);
		}
		apply_day_effects();
		update_label();
		if(auto failure = std::exchange(sim_worker.failure, nullptr)) std::rethrow_exception(failure);
	}
	// Called with the lock held after the interface acted: the simulation takes its date, player and clock.
	void push_sim_inputs() {
		sim_date = state.current_date;
		sim_player = authoritative_player();
		if(sim_worker.running != clock.running || sim_worker.speed != clock.speed) sim_worker.reschedule = true;
		sim_worker.running = clock.running;
		sim_worker.speed = clock.speed;
	}
	// Each frame: publish the newest days if the simulation is between days; never waits for a day to finish.
	void sim_sync_frame() {
		if(!sim_threaded) return;
		if(sim_worker.serial == published_serial) return;
		if(clock.running && clock.speed >= preview_clock::max_speed && std::chrono::steady_clock::now() - last_publish < fast_publish_interval)
			return;
		std::unique_lock lock(sim_worker.mutex, std::try_to_lock);
		if(!lock) {
			sim_worker.ui_waiting = true; // the simulation stops after its day; the next frame publishes
			return;
		}
		publish_snapshot();
		sim_worker.ui_waiting = false;
		lock.unlock();
		sim_worker.wake.notify_all();
	}
	// Runs f between two days on the authoritative state (see preview_sim_worker), then publishes it. Without the
	// simulation thread, or inside a transaction, f simply runs.
	// command: a player's command (counted in command_sequence, the last committed command a save records); false for
	// the host's own reads and writes (capture_campaign, replace_campaign).
	template<class F>
	void sim_transaction(F&& f, bool command = true) {
		if(in_sim_transaction) {
			f();
			return;
		}
		if(command) ++command_sequence;
		if(!sim_threaded) {
			f();
			return;
		}
		sim_worker.ui_waiting = true;
		std::unique_lock lock(sim_worker.mutex);
		preview_catalog_swap(data.catalog, worker_catalog);
		sim_target = &data.catalog;
		in_sim_transaction = true;
		state.current_date = sim_date;
		std::exception_ptr failure;
		try {
			apply_day_effects();
			f();
		} catch(...) {
			failure = std::current_exception();
		}
		push_sim_inputs();
		in_sim_transaction = false;
		sim_target = &worker_catalog;
		preview_catalog_swap(data.catalog, worker_catalog);
		try {
			publish_snapshot();
		} catch(...) {
			if(!failure) failure = std::current_exception();
		}
		sim_worker.ui_waiting = false;
		lock.unlock();
		sim_worker.wake.notify_all();
		if(failure) std::rethrow_exception(failure);
	}
	// Campaign persistence (world_preview_campaign.hpp, Harbor #26). Both run on the interface thread, between two days.
	uint64_t command_sequence = 0; // player command transactions committed (sim_transaction with command = true)
	std::array<std::mt19937*, 8> campaign_dice() {
		return {&military_dice, &event_dice, &ai_spend_dice, &ai_build_dice, &ai_war_dice, &ai_rival_dice, &ai_alliance_dice, &colony_dice};
	}
	// The authoritative state at the current day boundary, owned by the caller: the simulation is held only while it is
	// copied, so encoding it (CatalogCapture, the native writer) can run on any thread afterwards.
	preview_campaign_capture capture_campaign() {
		preview_campaign_capture out;
		sim_transaction([&] {
			auto& sim = data.catalog; // inside the transaction: the authoritative catalog
			preview_campaign_copy_state(out.catalog, sim);
			out.date = int32_t(state.current_date.value);
			out.player = authoritative_player();
			out.tick = sim.campaign_tick;
			out.last_sequence = command_sequence;
			out.event_months = event_months;
			const auto dice = campaign_dice();
			for(size_t k = 0; k < dice.size(); ++k) out.dice[k] = *dice[k];
			out.content_key = preview_campaign_content_key(sim);
		}, false);
		return out;
	}
	// Replaces the campaign with a capture (a resumed save). Validated first (preview_campaign_validate); on any failure
	// the previous state is kept and the reason returned. On success the clock is paused, the map's ownership views,
	// labels and panels are rebuilt from the new state, caches keyed by catalog and day are invalidated, and the date,
	// player, dice, pulse month and command sequence become the capture's. Returns empty on success.
	std::string replace_campaign(preview_campaign_capture capture) {
		std::string error;
		clock.pause(true);
		sim_transaction([&] {
			auto& current = data.catalog;
			error = preview_campaign_validate(capture, current);
			if(!error.empty()) return;
			preview_campaign_capture previous;
			preview_campaign_copy_state(previous.catalog, current);
			const auto previous_date = state.current_date;
			const auto previous_player = authoritative_player();
			const auto dice = campaign_dice();
			std::array<std::mt19937, 8> previous_dice;
			for(size_t k = 0; k < dice.size(); ++k) previous_dice[k] = *dice[k];
			const auto previous_months = event_months;
			const auto previous_sequence = command_sequence;
			const auto install = [&](preview_campaign_capture& from) {
				const auto former_owners = current.owners;
				const auto former_controllers = current.controllers;
				preview_catalog_swap(current, from.catalog); // the capture's state, the loaded content's kept members
				for(size_t id = 1; id < current.owners.size(); ++id)
					if(id < former_owners.size() && (former_owners[id] != current.owners[id] || former_controllers[id] != current.controllers[id]) &&
							id < current.paintable_land.size() && current.paintable_land[id])
						ownership_view_queue.push_back({uint16_t(id), former_owners[id], former_owners[id] != current.owners[id], true});
			};
			try {
				install(capture);
				state.current_date.value = decltype(state.current_date.value)(capture.date); // the raw value (sys::date(v) stores v + 1)
				sim_date = state.current_date;
				if(primary_seat) primary_seat = capture.player; // the local seat stays in view
				else if(capture.player != frontend.playing_country()) { if(capture.player) frontend.enter_campaign(capture.player); else frontend.exit_campaign(); }
				current.player = capture.player;
				for(size_t k = 0; k < dice.size(); ++k) *dice[k] = capture.dice[k];
				event_months = capture.event_months;
				command_sequence = capture.last_sequence;
				++preview_campaign_epoch;
				dirty_label_countries.assign(current.countries.size(), true);
				apply_ownership_views();
				frontend.invalidate();
				// MERCATOR_CAMPAIGN_DUMP_AFTER_REPLACE=<file>: the installed state as the digest reads it (<file>) and the
				// state dump (<file>.state), so a cold install and an in-memory capture can be compared at the same tick.
				if(char path[512] = {}; GetEnvironmentVariableA("MERCATOR_CAMPAIGN_DUMP_AFTER_REPLACE", path, sizeof(path))) {
					std::array<std::mt19937, 8> installed;
					for(size_t k = 0; k < dice.size(); ++k) installed[k] = *dice[k];
					std::ofstream(path) << "date " << state.current_date.value << " player " << current.player << " sequence " << command_sequence
						<< " event_months " << event_months << preview_campaign_digest_text(current, installed) << preview_alliance_cache_text(current) << '\n';
					write_state_dump((std::string(path) + ".state").c_str());
				}
			} catch(std::exception const& e) {
				error = std::string("replacement failed, previous state kept: ") + e.what();
				install(previous);
				state.current_date = previous_date;
				sim_date = previous_date;
				if(primary_seat) primary_seat = previous_player;
				else if(previous_player != frontend.playing_country()) { if(previous_player) frontend.enter_campaign(previous_player); else frontend.exit_campaign(); }
				current.player = previous_player;
				for(size_t k = 0; k < dice.size(); ++k) *dice[k] = previous_dice[k];
				event_months = previous_months;
				command_sequence = previous_sequence;
				++preview_campaign_epoch;
				apply_ownership_views();
				frontend.invalidate();
			}
		}, false);
		return error;
	}

	// Applied on the render thread by a caller supplying compact preview identifiers.
	// A change of owner or controller as the simulation makes it (owners, controllers, the countries' owned counts),
	// with the view's part (palette, border textures, boundaries, labels) queued for the interface thread: the day step
	// calls this; ownership_view_queue is drained by apply_ownership_views after the day.
	struct pending_ownership { uint16_t id; unsigned former; bool owner_changed; bool defer_strips; };
	std::vector<pending_ownership> ownership_view_queue;
	bool simulate_ownership(uint16_t id, unsigned owner, unsigned controller, bool defer_strips = false) {
		auto& catalog = sim_catalog();
		if(!id || id >= catalog.paintable_land.size() || !catalog.paintable_land[id] ||
				owner >= catalog.countries.size() || controller >= catalog.countries.size() || (!owner && controller))
			throw std::invalid_argument("Invalid preview province, owner or controller");
		const auto former = catalog.owners[id];
		if(former == owner && catalog.controllers[id] == controller) return false;
		catalog.controllers[id] = controller;
		catalog.owners[id] = owner;
		if(former != owner) {
			if(former) --catalog.countries[former].owned;
			if(owner) ++catalog.countries[owner].owned;
		}
		ownership_view_queue.push_back({id, former, former != owner, defer_strips});
		return true;
	}
	// The view's part of one change, after the simulation made it.
	preview_boundaries::update_result apply_ownership_view(pending_ownership const& change) {
		auto const& catalog = data.catalog;
		const auto id = change.id;
		const auto owner = catalog.owners[id];
		{ const preview_clock_profile _p("ownership: palette"); update_province_palette(id); }
		preview_boundaries::update_result update;
		upload_border_controllers();
		if(change.owner_changed) {
			const preview_clock_profile _p("ownership: owner");
			const std::array<uint16_t, 2> lookup{uint16_t(owner), catalog.lakes.size() > id ? catalog.lakes[id] : uint8_t(0)};
			glBindTexture(GL_TEXTURE_2D, border_owners);
			glTexSubImage2D(GL_TEXTURE_2D, 0, id & 255, id >> 8, 1, 1, GL_RG_INTEGER, GL_UNSIGNED_SHORT, lookup.data());
			{ const preview_clock_profile _b("ownership: boundaries"); update = boundaries.update_province_owner(id, change.former, catalog.owners, change.defer_strips); }
			if(!data.synthetic) {
				dirty_label_countries.resize(catalog.countries.size());
				if(change.former) dirty_label_countries[change.former] = true;
				if(owner) dirty_label_countries[owner] = true;
				const preview_clock_profile _l("ownership: labels");
				labels.invalidate_layout();
				labels.rename_province(catalog, id);
			}
		}
		if(!data.synthetic && (selected == id || (country && (country == change.former || country == owner)))) update_label();
		return update;
	}
	// Changes to one province since the last drain are applied as one, from its first former owner to its owner now (the
	// boundaries are rebuilt from the former owner against the current owners).
	// Countries whose colour changed since the map was painted (change_tag gives a country its new tag's colour): their
	// provinces are repainted and their names relabelled.
	std::vector<uint32_t> painted_colors;
	void apply_color_changes() {
		auto& catalog = data.catalog;
		if(painted_colors.size() != catalog.countries.size()) {
			const bool first = painted_colors.empty();
			painted_colors.resize(catalog.countries.size());
			if(first) { for(size_t i = 0; i < catalog.countries.size(); ++i) painted_colors[i] = catalog.countries[i].color; return; }
		}
		bool changed = false;
		for(size_t i = 1; i < catalog.countries.size(); ++i) {
			if(painted_colors[i] == catalog.countries[i].color) continue;
			painted_colors[i] = catalog.countries[i].color;
			changed = true;
			if(i < dirty_label_countries.size()) dirty_label_countries[i] = true;
			for(size_t id = 1; id < catalog.owners.size() && id < catalog.paintable_land.size(); ++id)
				if(catalog.paintable_land[id] && (catalog.owners[id] == i || catalog.controllers[id] == i)) update_province_palette(uint16_t(id));
		}
		if(changed) upload_border_controllers();
	}
	void apply_ownership_views() {
		if(hwnd) apply_color_changes();
		if(!hwnd) { ownership_view_queue.clear(); return; } // MERCATOR_HEADLESS: no map to update
		auto queue = std::move(ownership_view_queue);
		ownership_view_queue.clear();
		std::vector<pending_ownership> merged;
		std::unordered_map<uint16_t, size_t> at;
		for(auto const& change : queue) {
			if(const auto found = at.find(change.id); found != at.end()) merged[found->second].defer_strips = merged[found->second].defer_strips && change.defer_strips;
			else { at.emplace(change.id, merged.size()); merged.push_back(change); }
		}
		for(auto& change : merged) {
			change.owner_changed = change.former != data.catalog.owners[change.id];
			apply_ownership_view(change);
		}
	}
	// These updates leave the imported historical snapshot and simulation state intact.
	// defer_strips: the border strips are rebuilt at the next draw instead of now (boundaries.flush_strips).
	// The simulation's and the view's part at once (interface actions, tests).
	preview_boundaries::update_result set_province_ownership(uint16_t id, unsigned owner, unsigned controller, bool defer_strips = false) {
		apply_ownership_views();
		if(!simulate_ownership(id, owner, controller, defer_strips)) return {};
		const auto change = ownership_view_queue.back();
		ownership_view_queue.pop_back();
		return apply_ownership_view(change);
	}

	// The occupied border strips' sides: each province's controller and that controller's colour where it is occupied.
	void upload_border_controllers() {
		auto const& catalog = data.catalog;
		std::vector<uint32_t> colors(catalog.controllers.size(), 0u);
		for(size_t id = 1; id < colors.size(); ++id) {
			const auto owner = id < catalog.owners.size() ? catalog.owners[id] : 0u, controller = catalog.controllers[id];
			if(owner && controller && controller != owner && controller < catalog.countries.size())
				colors[id] = catalog.countries[controller].color | 0xff000000u;
		}
		boundaries.set_controllers(catalog.controllers, colors);
		if(!data.synthetic) boundaries.set_owner_colors(catalog.political_colors);
	}
	void set_country_color(unsigned country_id, uint32_t color) {
		auto& catalog = data.catalog;
		if(!country_id || country_id >= catalog.countries.size()) throw std::invalid_argument("Invalid preview country");
		color |= 0xff000000u;
		auto& entry = catalog.countries[country_id];
		if(entry.color == color) return;
		entry.color = color;
		for(size_t id = 1; id < catalog.owners.size(); ++id)
			if(catalog.paintable_land[id] && (catalog.owners[id] == country_id || catalog.controllers[id] == country_id))
				update_province_palette(uint16_t(id));
		upload_border_controllers();
	}

	void update_province_palette(uint16_t id) {
		auto& catalog = data.catalog;
		const auto owner = catalog.owners[id], controller = catalog.controllers[id];
		const auto color = owner ? catalog.countries[owner].color : rgb(190, 184, 167);
		const auto upload = [&](GLuint texture, uint32_t pixel) {
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexSubImage2D(GL_TEXTURE_2D, 0, id & 255, id >> 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
		};
		const auto fill = owner ? color : color & 0x00ffffffu;
		if(data.synthetic) {
			if(data.colors[id] != color) upload(palette, color);
		} else {
			using mode = preview_map_mode;
			if(!diagnostic_mode() && catalog.political_colors[id] != fill) upload(palette, fill);
			if(map_mode == mode::countries && data.colors[id] != color) upload(palette, color);
			catalog.political_colors[id] = fill;
			catalog.palettes[unsigned(mode::countries) - 2][id] = color;
			if(owner) {
				const auto empire = empire_color(id);
				if(map_mode == mode::empire && catalog.palettes[unsigned(mode::empire) - 2][id] != empire) upload(palette, empire);
				catalog.palettes[unsigned(mode::empire) - 2][id] = empire;
				if(map_mode == mode::empire && occupation_palette) upload(occupation_palette, empire_stripe(id));
			}
			relations_dirty = true;
			const auto occupation = owner && controller != owner ? catalog.countries[controller].color : 0u;
			if(catalog.occupation_colors[id] != occupation) {
				catalog.occupations -= catalog.occupation_colors[id] != 0;
				catalog.occupations += occupation != 0;
				catalog.occupation_colors[id] = occupation;
				if(occupation_palette && !diagnostic_mode()) upload(occupation_palette, occupation);
			}
		}
		data.colors[id] = color;
	}

	void refresh_territory_labels() {
		// Inside a transaction the catalog's countries are the simulation's; the labels are laid out on the snapshot.
		if(dirty_label_countries.empty() || in_sim_transaction) return;
		auto& catalog = data.catalog;
		const auto& raster = state.map_state.map_data;
		std::vector<uint16_t> territory(catalog.owners.size());
		for(size_t id = 1; id < territory.size(); ++id) {
			const auto owner = catalog.owners[id];
			if(catalog.paintable_land[id] && dirty_label_countries[owner]) territory[id] = uint16_t(owner);
		}
		auto old_paths = std::move(catalog.label_paths);
		auto old_points = std::move(catalog.label_points);
		std::vector<std::pair<uint32_t, uint32_t>> old_ranges;
		old_ranges.reserve(catalog.countries.size());
		for(auto const& entry : catalog.countries) old_ranges.emplace_back(entry.first_path, entry.last_path);
		std::vector<uint8_t> water_provinces(catalog.owners.size());
		const auto first_water = province::to_map_id(state.province_definitions.first_sea_province);
		for(size_t id = 1; id < water_provinces.size(); ++id) water_provinces[id] = first_water && id >= first_water;
		{
			const preview_clock_profile _p("labels: country paths");
			build_preview_label_paths(catalog, raster.size_x, raster.size_y, raster.province_id_map, territory, water_provinces);
		}
		for(size_t i = 1; i < catalog.countries.size(); ++i) {
			auto& entry = catalog.countries[i];
			if(dirty_label_countries[i]) {
				entry.has_label_anchor = entry.first_path != entry.last_path;
				if(entry.has_label_anchor) entry.label_anchor = catalog.label_paths[entry.first_path].interior;
				continue;
			}
			entry.first_path = uint32_t(catalog.label_paths.size());
			const auto [first, end_path] = old_ranges[i];
			for(auto j = first; j < end_path; ++j) {
				auto path = old_paths[j];
				const auto points = std::span(old_points).subspan(path.first_point, path.point_count);
				path.first_point = uint32_t(catalog.label_points.size());
				catalog.label_points.insert(catalog.label_points.end(), points.begin(), points.end());
				catalog.label_paths.push_back(path);
			}
			entry.last_path = uint32_t(catalog.label_paths.size());
		}
		dirty_label_countries.clear();
		labels.invalidate_territory(catalog);
		if(dynasty_labels) refresh_label_groups(); // owners or rulers may have changed
	}

	void toggle_country_panel() {
		if(!country) return;
		country_panel = !country_panel;
		update_label();
	}
	void select_map_mode(preview_map_mode mode) {
		frontend.clear_map_icon_hits(); // the trade mode's clickable panels belong to the last frame drawn in it
		if(data.synthetic || (mode == preview_map_mode::terrain && !terrain_available())) return;
		const bool previous_diagnostic = diagnostic_mode();
		map_mode = mode;
		terrain = mode == preview_map_mode::terrain;
		if(mode == preview_map_mode::empire) refresh_empire_palette();
		if(mode == preview_map_mode::religions) refresh_religion_palette();
		refresh_stripes();
		relations_dirty = true;
		if(diagnostic_mode() || previous_diagnostic) {
			auto& raster = state.map_state.map_data;
			raster.gen_prov_color_texture(palette,
				diagnostic_mode() ? data.catalog.palettes[unsigned(mode) - 2] : data.catalog.political_colors);
			terrain_mix = 0.f;
		}
		refresh_relations_map(true);
		update_label();
	}
	// EU4's empire map mode (MAPMODE_EMPIRE, button GFX_mapmode_empire): FUN_1412eea00 colours a province by its owner,
	// the Emperor (DAT_14233fe78 +0x15e0), an elector (country +0x288b) or a free city (FUN_14040a790), each with its
	// NGraphics MAPMODE_EMPIRE_PROVINCE_FOR_* colour; otherwise a province in the Empire (+0x958 bit 0x20) takes
	// MAPMODE_PERPETUAL_DIET_LOCATION when it is the diet's seat (FUN_1409e2c80; no seat at the start, not modelled) or
	// MAPMODE_EMPIRE_PROVINCE_FOR_DEFAULT, and any other province the 0.5 grey at DAT_141fd54d8. Unowned and water
	// provinces keep their built colours. The stripes of pass 5 of FUN_1412fdcb0 are not drawn yet.
	uint32_t empire_color(size_t id) const {
		auto const& catalog = data.catalog;
		const auto define = [&](std::string_view prefix) {
			const auto channel = [&](char c, double fallback) {
				std::string key = "NGraphics." + std::string(prefix) + "_" + c;
				return uint8_t(std::clamp(catalog.defines.get(key, fallback), 0.0, 1.0) * 255.0);
			};
			return rgb(channel('R', 0), channel('G', 0), channel('B', 0));
		};
		const auto owner = catalog.owners[id];
		auto const& holder = catalog.countries[owner];
		if(holder.is_emperor) return define("MAPMODE_EMPIRE_PROVINCE_FOR_EMPEROR");
		if(holder.is_elector) return define("MAPMODE_EMPIRE_PROVINCE_FOR_ELECTOR");
		if(holder.free_city) return define("MAPMODE_EMPIRE_PROVINCE_FOR_FREE_CITY");
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].hre) return define("MAPMODE_EMPIRE_PROVINCE_FOR_DEFAULT");
		return rgb(127, 127, 127);
	}
	// EU4's religion map mode (MAPMODE_RELIGION, mode 2; FUN_140822580): FUN_1412f0b40 case 2 colours a land province
	// by its religion (province +0x448, the religion's colour at +0xe0), from the province's current religion so that
	// conversions show. (The case's variant behind its local flag, reading a rebel controller's religion, is not modelled.)
	void refresh_religion_palette() {
		auto& catalog = data.catalog;
		auto& palette_colors = catalog.palettes[unsigned(preview_map_mode::religions) - 2];
		for(size_t id = 1; id < catalog.province_profiles.size() && id < palette_colors.size(); ++id) {
			auto const& profile = catalog.province_profiles[id];
			if(profile.kind != preview_province_kind::land || profile.religion_key.empty()) continue;
			if(const auto color = catalog.religion_colors.find(profile.religion_key); color != catalog.religion_colors.end())
				palette_colors[id] = color->second;
		}
	}
	// The religion mode's stripes (FUN_1406ec450 gives mode 2 stripe pass 4 of FUN_1412fdcb0): an owned province whose
	// religion is not one its owner holds (FUN_14036e300: the state religion +0xf30 or the secondary religion +0xf38)
	// stripes in the owner's state religion colour (religion +0xf0..+0xf8), alpha 255. FUN_14036e300's harmonized
	// religions (FUN_140a7eed0, FUN_1403ec320 / FUN_1403ec3c0) are not modelled, so a harmonized faith still stripes.
	uint32_t religion_stripe(size_t id) const {
		auto const& catalog = data.catalog;
		const auto owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(!owner || owner >= catalog.countries.size() || id >= catalog.province_profiles.size()) return 0;
		auto const& profile = catalog.province_profiles[id];
		auto const& c = catalog.countries[owner];
		if(profile.kind != preview_province_kind::land || profile.religion_key.empty() || c.religion_key.empty()) return 0;
		if(profile.religion_key == c.religion_key || (!c.secondary_religion_key.empty() && profile.religion_key == c.secondary_religion_key)) return 0;
		const auto color = catalog.religion_colors.find(c.religion_key);
		return color == catalog.religion_colors.end() ? 0u : (color->second & 0xffffffu) | 0xffu << 24;
	}
	void refresh_empire_palette() {
		auto& palette_colors = data.catalog.palettes[unsigned(preview_map_mode::empire) - 2];
		for(size_t id = 1; id < data.catalog.owners.size() && id < palette_colors.size(); ++id)
			if(data.catalog.owners[id]) palette_colors[id] = empire_color(id);
	}
	// The empire mode's stripes (pass 5 of FUN_1412fdcb0): a province outside the Empire whose owner's capital is in it
	// takes the owner's empire colour (FUN_1412eea00); a province in the Empire whose owner, or for a subject its top
	// overlord, has its capital outside (FUN_1409e2d30, CAPITAL_NOT_IN_EMPIRE / OVERLORD_CAPITAL_NOT_IN_EMPIRE) takes
	// (255, 216, 0), or (255, 100, 0) when the owner is a subject. FUN_1409e2d30's exception for the Emperor's own
	// overlord chain (a flag at +0xbe1 on the Emperor's list) is not modelled.
	uint32_t empire_stripe(size_t id) const {
		auto const& catalog = data.catalog;
		const auto owner = catalog.owners[id];
		if(!owner || id >= catalog.province_profiles.size()) return 0;
		const auto in_empire = [&](size_t province) { return province && province < catalog.province_profiles.size() && catalog.province_profiles[province].hre; };
		const auto capital_in_empire = [&](unsigned country) { return in_empire(catalog.countries[country].capital); };
		if(!catalog.province_profiles[id].hre) return capital_in_empire(owner) ? empire_color(id) : 0u;
		auto top = owner;
		for(unsigned guard = 0; catalog.countries[top].overlord && guard < 16; ++guard) top = catalog.countries[top].overlord;
		if(capital_in_empire(top)) return 0;
		return rgb(255, catalog.countries[owner].overlord ? 100 : 216, 0);
	}
	// The stripe layer shows occupation in the political and terrain modes, the empire stripes in the empire mode and
	// nothing in the other modes.
	void refresh_stripes() {
		if(!occupation_palette || data.synthetic) return;
		auto const& catalog = data.catalog;
		if(!diagnostic_mode()) {
			state.map_state.map_data.gen_prov_color_texture(occupation_palette, catalog.occupation_colors);
			return;
		}
		std::vector<uint32_t> stripes(catalog.occupation_colors.size(), 0u);
		if(map_mode == preview_map_mode::empire)
			for(size_t id = 1; id < stripes.size() && id < catalog.owners.size(); ++id) stripes[id] = empire_stripe(id);
		if(map_mode == preview_map_mode::religions)
			for(size_t id = 1; id < stripes.size() && id < catalog.owners.size(); ++id) stripes[id] = religion_stripe(id);
		// Trade goods mode (0x17) is stripe pass 0xf (FUN_1406ec450): with no good picked, a province whose latent goods
		// list (+0x468, FUN_140a03880) is not empty stripes in its first latent good's colour (good +0x98..+0xa0, x 255).
		// EU4 writes the stripe alpha 200, which calculate_secondary multiplies into the mask. The picked-good view
		// (the bVar50 branch) and FUN_140a03880's filter arguments (0, 1) are not traced.
		if(map_mode == preview_map_mode::goods)
			for(size_t id = 1; id < stripes.size() && id < catalog.province_profiles.size(); ++id) {
				auto const& latent = catalog.province_profiles[id].latent_goods;
				if(latent.empty()) continue;
				if(const auto color = catalog.goods_colors.find(latent.front()); color != catalog.goods_colors.end())
					stripes[id] = (color->second & 0xffffffu) | 200u << 24;
			}
		state.map_state.map_data.gen_prov_color_texture(occupation_palette, stripes);
	}
	// EU4's diplomacy map mode (MAPMODE_DIPLOMACY, button GFX_mapmode_diplomatic), drawn for the selected country (the
	// player's when none is selected; FUN_140904a40). The base colours are case 5 of FUN_1412f0b40, the per-mode base
	// colour switch (each colour a float RGBA constant written as int(f * 255)): the selected country's own provinces
	// 141fd6a88 (0.1, 0.66, 0.1), or 141fd6868 (0.7, 1, 0.3) when the province's +0x4a8 list names it (FUN_140a28530; not
	// identified, not modelled); provinces it occupies 141fd68d8 (0.7, 1, 0.3); otherwise the owner's relation with it
	// (country +0x1510 entry, FUN_1400c9cc0), first match: fighting a war on the same side (+0x1c, the
	// NO_WAR_FIGHTING_WAR_TOGETHER field) 141fd7228 (0.05, 0.344, 0.05); a subject relation either way (+0x128,
	// FUN_140a69930) 141fd7298 (0.03, 0.76, 0.6); allied (+0x80, FUN_140a68d50) 141fd7308 (0.035, 0.426, 0.91); at war
	// (+0x50, the war list behind ATWARWITH) 141fd7378 (0.7, 0, 0); the +0x1948 object's list (FUN_1403739e0; not
	// identified, not modelled) 141fd73e8; royal marriage (+0x68) 141fd74c8 (0.4, 0.11, 0.58); a guarantee either way
	// (+0x1a0, GUARANTING / GUARANTEED) 141fd75f8 (0.5, 0.1, 0.9); a warning either way (+0x1b8, WARNED) 141fd7538
	// (1, 0.8, 0.3); the same federation (FUN_140373dc0) 141fd7458; support of independence (+0x170) 141fd7668; else
	// 141fd67f8 (0.5, 0.5, 0.5). Mercator has no warnings, federations or independence support, so those never match.
	// Unowned and water provinces keep their built colours.
	static constexpr uint32_t eu4_float_color(float r, float g, float b) {
		return 0xff000000u | uint32_t(int(r * 255.f)) | uint32_t(int(g * 255.f)) << 8 | uint32_t(int(b * 255.f)) << 16;
	}
	// The country the relations modes show: the owner of the selected province (clicking another nation shows its cores,
	// claims and relations, as EU4's diplomatic mode does), else the player's.
	unsigned relations_country() const {
		if(selected && selected < data.catalog.owners.size() && data.catalog.owners[selected]) return data.catalog.owners[selected];
		return country ? country : frontend.playing_country();
	}
	uint32_t relations_color(size_t id, unsigned focus) const {
		auto const& catalog = data.catalog;
		const auto owner = catalog.owners[id];
		if(owner == focus) return eu4_float_color(0.1f, 0.66f, 0.1f);
		if(catalog.controllers[id] == focus) return eu4_float_color(0.7f, 1.f, 0.3f);
		auto const& o = catalog.countries[owner];
		auto const& s = catalog.countries[focus];
		const auto has = [](std::vector<unsigned> const& list, unsigned x) { return std::ranges::find(list, x) != list.end(); };
		bool together = false, enemies = false;
		for(auto const& war : catalog.wars) {
			const bool oa = has(war.attackers, owner), od = has(war.defenders, owner);
			const bool sa = has(war.attackers, focus), sd = has(war.defenders, focus);
			together = together || (oa && sa) || (od && sd);
			enemies = enemies || (oa && sd) || (od && sa);
		}
		if(together) return eu4_float_color(0.05f, 0.344f, 0.05f);
		if(o.overlord == focus || s.overlord == owner) return eu4_float_color(0.03f, 0.76f, 0.6f);
		if(has(o.allies, focus)) return eu4_float_color(0.035f, 0.426f, 0.91f);
		if(enemies) return eu4_float_color(0.7f, 0.f, 0.f);
		if(has(o.royal_marriages, focus)) return eu4_float_color(0.4f, 0.11f, 0.58f);
		if(has(o.guaranteed_by, focus) || has(s.guaranteed_by, owner)) return eu4_float_color(0.5f, 0.1f, 0.9f);
		return eu4_float_color(0.5f, 0.5f, 0.5f);
	}
	// The diplomacy mode's stripes (pass 6 of FUN_1412fdcb0, chosen by FUN_1406ec450): on the selected country's own
	// provinces (25, 168, 25) where it has no core (FUN_140098840; (25, 198, 198) when FUN_140a1b9d0 finds a +0x4d8 entry
	// of type 6, and the FUN_140a284e0 case, are not modelled); elsewhere DAT_141dc2500 (0.1, 0.66, 0.1) where it has a
	// core and DAT_141dc2510 (1, 0.78, 0.11) where it has a claim (province +0x4c0).
	uint32_t relations_stripe(size_t id, unsigned focus) const {
		auto const& catalog = data.catalog;
		if(id >= catalog.province_profiles.size()) return 0;
		auto const& profile = catalog.province_profiles[id];
		const bool core = std::ranges::find(profile.core_countries, focus) != profile.core_countries.end();
		if(catalog.owners[id] == focus) return core ? 0u : rgb(25, 168, 25);
		if(core) return eu4_float_color(0.1f, 0.66f, 0.1f);
		if(std::ranges::find(profile.claim_countries, focus) != profile.claim_countries.end()) return eu4_float_color(1.f, 0.78f, 0.11f);
		return 0;
	}
	// EU4's coalition map mode (MAPMODE_COALITION, button GFX_mapmode_coalition), drawn for the selected country: case 8 of
	// FUN_1412f0b40. The selected country's own provinces (0, 0, 1) (FUN_141512de0); a country in a coalition against it
	// (country +0x18f8) (1, 0, 0); otherwise, from the owner's aggressive expansion opinion of it (FUN_140383db0, the
	// aggressive_expansion modifier) and its opinion of it (+0x2380, clamped to the engine's -200..200, FUN_1402c6a60 /
	// FUN_1401d8500), with t = min(-AE, AG_FOR_MAX_COLOR_IN_COALITION_MAPMODE) / that define (0 when AE is positive):
	// below NDiplomacy.AE_COALITION_THRESHOLD a negative opinion blends amber to red by t and any other opinion green to
	// amber by 1 - opinion / 200; at or above the threshold (0.5, 0.5, 0.5) blends to green by t. The colours are the
	// NGraphics AGGRESSIVE_EXPANSION_GREEN / AMBER / RED defines (FUN_141513b10 blends). Unowned and water provinces keep
	// their built colours. The stripe pass 0x1e (a relation flag at +0x45) is not identified and not drawn.
	// Coalition stripes (FUN_1412fdcb0 pass 0x1e): another country's provinces are striped (25, 168, 25) while the selected
	// country holds a truce with their owner (relation +0x45 bit 0, which FUN_140a675b0 keeps set until the truce ends).
	uint32_t coalition_stripe(size_t id, unsigned focus) const {
		auto const& catalog = data.catalog;
		const unsigned owner = catalog.owners[id];
		if(!owner || owner == focus) return 0u;
		const bool truce = std::ranges::any_of(catalog.truces, [&](auto const& t) {
			return ((t.first == focus && t.second == owner) || (t.first == owner && t.second == focus)) &&
				state.current_date.value < t.until;
		});
		return truce ? rgb(25, 168, 25) : 0u;
	}
	uint32_t coalition_color(size_t id, unsigned focus) const {
		auto const& catalog = data.catalog;
		const auto owner = catalog.owners[id];
		if(owner == focus) return eu4_float_color(0.f, 0.f, 1.f);
		if(catalog.countries[owner].coalition_target == focus) return eu4_float_color(1.f, 0.f, 0.f);
		struct rgbf { float r, g, b; };
		const auto define = [&](char const* name) {
			const auto channel = [&](char c) { return float(catalog.defines.get(std::string("NGraphics.AGGRESSIVE_EXPANSION_") + name + "_" + c, 0.0)); };
			return rgbf{channel('R'), channel('G'), channel('B')};
		};
		const auto blend = [](rgbf a, rgbf b, float t) { return rgbf{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; };
		const auto ae = float(preview_ae_opinion(catalog, owner, focus));
		const auto threshold = float(catalog.defines.get_int("NDiplomacy.AE_COALITION_THRESHOLD", -50));
		const auto full = float(catalog.defines.get_int("NGraphics.AG_FOR_MAX_COLOR_IN_COALITION_MAPMODE", 150));
		const float t = -ae < 0.f ? 0.f : std::min(full, -ae) / full;
		rgbf c;
		if(threshold > ae) {
			const auto opinion = std::clamp(float(preview_opinion_points(catalog, owner, focus, nullptr)), -200.f, 200.f);
			c = opinion < 0.f ? blend(define("AMBER"), define("RED"), t) : blend(define("GREEN"), define("AMBER"), 1.f - opinion / 200.f);
		} else {
			c = blend(rgbf{.5f, .5f, .5f}, define("GREEN"), t);
		}
		return eu4_float_color(c.r, c.g, c.b);
	}
	// EU4's institutions map mode (button GFX_mapmode_institutions) with no institution picked: case 0x1d of FUN_1412f0b40.
	// An owned province's share of the institutions that have appeared (gamestate +0x22a0, FUN_140770fe0) that it holds
	// fully (presence above 99999 thousandths, FUN_140a28630), in thousandths, picks a colour on FUN_141513bf0's
	// three-stop ramp 141fd5538 (0.85, 0.2, 0.2) - 141fd55a8 (0.85, 0.85, 0.2) - 141fd5618 (0.2, 0.85, 0.2); red when none has
	// appeared. Unowned and water provinces keep their built colours. The stripes (pass 0x18: the latest institution
	// still spreading into the province) are not drawn.
	uint32_t institutions_color(size_t id) const {
		auto const& catalog = data.catalog;
		int appeared = 0, held = 0;
		for(size_t i = 0; i < catalog.institution_spawned.size(); ++i) {
			if(!catalog.institution_spawned[i]) continue;
			++appeared;
			if(id < catalog.province_institutions.size() && i < catalog.province_institutions[id].size() && catalog.province_institutions[id][i] >= 100.f) ++held;
		}
		const float share = appeared > 0 ? float(held * 1000 / appeared) / 1000.f : 0.f;
		struct rgbf { float r, g, b; };
		const rgbf red{0.85f, 0.2f, 0.2f}, yellow{0.85f, 0.85f, 0.2f}, green{0.2f, 0.85f, 0.2f};
		const auto blend = [](rgbf a, rgbf b, float t) { return rgbf{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; };
		const float t = std::clamp(share, 0.f, 1.f);
		const auto c = t >= .5f ? blend(yellow, green, (t - .5f) * 2.f) : blend(red, yellow, t * 2.f);
		return eu4_float_color(c.r, c.g, c.b);
	}
	// The institutions map mode's stripes (FUN_1412fdcb0 pass 0x18, no institution picked): an owned province whose
	// appeared institutions include one under 100% there with a positive yearly speed (FUN_140854740,
	// preview_institution_speed) takes the highest such index i; t = i / the index of the last appeared institution
	// (thousandths), on the same red-yellow-green ramp (DAT_1424635f0 / 590 / 5c0: 141dc2520 / 2540 / 2530). Else no stripe.
	uint32_t institutions_stripe(size_t id) const {
		auto const& catalog = data.catalog;
		if(id >= catalog.owners.size() || !catalog.owners[id] || id >= catalog.province_institutions.size()) return 0u;
		int last_appeared = -1, spreading = -1;
		const int year = preview_calendar_year(catalog);
		for(size_t i = 0; i < catalog.institution_spawned.size() && i < catalog.institutions.size(); ++i) {
			if(!catalog.institution_spawned[i]) continue;
			last_appeared = int(i);
			const float progress = i < catalog.province_institutions[id].size() ? catalog.province_institutions[id][i] : 0.f;
			if(progress < 100.f && preview_institution_speed(catalog, i, uint16_t(id), year) > 0.0) spreading = int(i);
		}
		if(spreading < 0) return 0u;
		const float t = std::clamp(last_appeared < 1 ? 0.f : float(spreading * 1000000 / (last_appeared * 1000)) / 1000.f, 0.f, 1.f);
		struct rgbf { float r, g, b; };
		const rgbf red{0.85f, 0.2f, 0.2f}, yellow{0.85f, 0.85f, 0.2f}, green{0.2f, 0.85f, 0.2f};
		const auto blend = [](rgbf x, rgbf y, float u) { return rgbf{x.r + (y.r - x.r) * u, x.g + (y.g - x.g) * u, x.b + (y.b - x.b) * u}; };
		const auto c = t >= .5f ? blend(yellow, green, (t - .5f) * 2.f) : blend(red, yellow, t * 2.f);
		return eu4_float_color(c.r, c.g, c.b);
	}
	// EU4's dynasty map mode (button GFX_mapmode_dynasty): case 0x21 of FUN_1412f0b40. An owned province takes its owner's
	// dynasty colour (FUN_14030fa50: the monarch's dynasty (+0x1280) unless it is a regent (+0x78), else the heir's (+0x1298),
	// else none, and a province without one keeps the 0.5 grey): FUN_1405b9980 hashes the dynasty name (h = (c
	// + h) * 61 over its Windows-1252 bytes as signed chars) and gives each new hash the next common/dynasty_colors entry
	// in turn, wrapping, for the rest of the session; the map walks provinces in id order, so the first owners met take
	// the first colours. Unowned and water provinces keep their built colours.
	std::unordered_map<int32_t, size_t> dynasty_slots;
	size_t dynasty_next = 0;
	uint32_t dynasty_color(size_t id) {
		auto const& catalog = data.catalog;
		auto const& owner = catalog.countries[catalog.owners[id]];
		static const std::wstring none;
		auto const& name = !owner.ruler.empty() && !owner.regency ? owner.ruler_dynasty : !owner.heir.empty() ? owner.heir_dynasty : none;
		// FUN_14030fa50 first checks the government (country +0x1420, else the default): without the monarchy attribute
		// (FUN_1407ac1a0, attribute 0xf0) the country has no dynasty unless attribute 0xc8 (FUN_1407ac600, feature-gated,
		// not yet identified) is set and has_meritocracy (0xd0, FUN_1407ac710) is not. Florence's signoria in 1444 takes
		// no colour, which moves de Valois to EU4's slot. The unidentified branch is left out.
		if(owner.gov_known && !owner.gov_monarchy) return eu4_float_color(0.5f, 0.5f, 0.5f);
		if(name.empty() || catalog.dynasty_colors.empty()) return eu4_float_color(0.5f, 0.5f, 0.5f);
		std::string bytes(name.size() * 2 + 1, '\0');
		const int written = WideCharToMultiByte(1252, 0, name.data(), int(name.size()), bytes.data(), int(bytes.size()), nullptr, nullptr);
		bytes.resize(size_t(std::max(written, 0)));
		uint32_t hash = 0;
		for(const char c : bytes) hash = (uint32_t(int32_t(static_cast<signed char>(c))) + hash) * 61u;
		auto [slot, fresh] = dynasty_slots.try_emplace(int32_t(hash), dynasty_next);
		if(fresh) dynasty_next = (dynasty_next + 1) % catalog.dynasty_colors.size();
		auto const& rgb8 = catalog.dynasty_colors[slot->second % catalog.dynasty_colors.size()];
		return eu4_float_color(float(rgb8[0]) / 255.f, float(rgb8[1]) / 255.f, float(rgb8[2]) / 255.f);
	}
	// EU4's devastation map mode (button GFX_mapmode_devastation): case 0x3f of FUN_1412f0b40. Each province starts grey,
	// 141fd54c8 (0.5, 0.5, 0.5). A devastated one (devastation above 0) is (0.5 + devastation / 200, 0.2, 0.2): the case
	// body at 0x1412f5f45 sets the colour's blue (+0x18, FUN_141513ad0) and green (+0x14, FUN_141513a90) to 0.2 and its red
	// (+0x10, FUN_141513a50) to devastation / 200 + 0.5. Otherwise an owned one whose state is prosperous (FUN_140abbec0,
	// taken to be prosperity at 100) is green, 141fd5618 (0.2, 0.85, 0.2). Applied to owned provinces only, as the other
	// modes here.
	uint32_t devastation_color(size_t id) const {
		auto const& catalog = data.catalog;
		const double d = id < catalog.province_devastation.size() ? catalog.province_devastation[id] : 0.0;
		if(d > 0.0) {
			return eu4_float_color(float(d) / 200.f + 0.5f, 0.2f, 0.2f);
		}
		const unsigned owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(owner && id < catalog.province_profiles.size()) {
			const auto found = catalog.state_prosperity.find(catalog.province_profiles[id].area_key + "|" + std::to_string(owner));
			if(found != catalog.state_prosperity.end() && found->second >= 100.0) return eu4_float_color(0.2f, 0.85f, 0.2f);
		}
		return eu4_float_color(0.5f, 0.5f, 0.5f);
	}
	// EU4's local autonomy map mode (button GFX_mapmode_local_autonomy): case 0x18 of FUN_1412f0b40, body at 0x1412fcf46.
	// A province whose owner (+0x468) is the player (FUN_140904a40; tags compared by FUN_1400985b0) is coloured by its
	// autonomy (FUN_140a1a430) / 100 = t through FUN_141512de0 (r, g, b, a): (2t, 1, 0) below 0.5, (1, 1 - 2(t - 0.5), 0)
	// from 0.5, green through yellow to red. Every other province is 0x7f grey.
	uint32_t autonomy_color(size_t id) const {
		auto const& catalog = data.catalog;
		const unsigned player = frontend.playing_country();
		if(!player || id >= catalog.owners.size() || catalog.owners[id] != player) return eu4_float_color(127.f / 255.f, 127.f / 255.f, 127.f / 255.f);
		const float t = float(preview_effective_autonomy(catalog, id) / 100.0);
		return t < 0.5f ? eu4_float_color(t + t, 1.f, 0.f) : eu4_float_color(1.f, 1.f - (t - 0.5f) * 2.f, 0.f);
	}
	// EU4's fort level map mode (button GFX_mapmode_fortlevel): case 0x19 of FUN_1412f0b40, body at 0x1412f9bc4. A land
	// province starts grey 141fd54c8 (0.5); with a fort (FUN_140a1edc0 > 0) its level / 9 = f lights one channel by its
	// controller (+0x470) against the player (FUN_140763810): (f, 0.2, 0.2) when the controller is not the player and is
	// at war with it (the controller's +0x14f8 list) or either is no country; else (0.2, f, 0.2) when the player has access
	// there (FUN_140368560, "HAS_ACCESS"; true for its own provinces); else (0.2, 0.2, f). Impassable provinces
	// (FUN_1400d00c0) end grey 141fd5df8 (0.37). Mercator's access: the player itself, its allies and its subject /
	// overlord links (access treaties and the rest of FUN_140368560 are not modelled). Not drawn: the red 141fd5538 that
	// replaces the colour when FUN_140144480 (province +0x8f4 == 2) holds under a game-state flag (+0x1e66 == 7 or
	// FUN_140099de0()+0xc), neither identified.
	uint32_t fort_color(size_t id) const {
		auto const& catalog = data.catalog;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const double level = id < catalog.province_profiles.size() ? catalog.province_profiles[id].fort_level : 0.0;
		if(level <= 0.0) return eu4_float_color(0.5f, 0.5f, 0.5f);
		const float f = float(level / 9.0);
		const unsigned player = frontend.playing_country();
		const unsigned controller = id < catalog.controllers.size() && catalog.controllers[id] ? catalog.controllers[id] : (id < catalog.owners.size() ? catalog.owners[id] : 0u);
		if(controller != player && (!controller || !player || preview_at_war(catalog, controller, player) || controller >= catalog.countries.size()))
			return eu4_float_color(f, 0.2f, 0.2f);
		const bool access = controller == player || preview_allied(catalog, player, controller) || catalog.countries[controller].overlord == player ||
			catalog.countries[player].overlord == controller;
		return access ? eu4_float_color(0.2f, f, 0.2f) : eu4_float_color(0.2f, 0.2f, f);
	}
	// EU4's unrest map mode (button GFX_mapmode_rebel): case 0xc of FUN_1412f0b40, body at 0x1412f7f03. A land province
	// whose owner (+0x468) is the player, or whose owner's overlord (FUN_14009a3b0) is, takes its unrest (FUN_140a07480)
	// u: above 0 the mix (FUN_141513b10) of 141fd55a8 (0.85, 0.85, 0.2) towards 141fd5538 (0.85, 0.2, 0.2) by
	// min(1, u / 20), else (0.15, 0.9, 0.15); a province not the player's own (FUN_1400d00a0) is then mixed halfway to
	// grey 141fd54c8. Others stay grey (0.5); impassable ones end 141fd5df8 (0.37). (Sea provinces take a colour of their
	// own and a check FUN_140a1def0 not read; they keep Mercator's.)
	uint32_t unrest_color(size_t id) const {
		auto const& catalog = data.catalog;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const unsigned player = frontend.playing_country();
		const unsigned owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(!player || !owner || owner >= catalog.countries.size() || (owner != player && catalog.countries[owner].overlord != player))
			return eu4_float_color(0.5f, 0.5f, 0.5f);
		const double u = preview_province_unrest(catalog, uint16_t(id)).total;
		glm::vec3 c = u > 0.0 ? glm::mix(glm::vec3(0.85f, 0.85f, 0.2f), glm::vec3(0.85f, 0.2f, 0.2f), float(std::min(1.0, u / 20.0))) : glm::vec3(0.15f, 0.9f, 0.15f);
		if(owner != player) c = glm::mix(c, glm::vec3(0.5f), 0.5f);
		return eu4_float_color(c.r, c.g, c.b);
	}
	// EU4's supply limit map mode (button GFX_mapmode_supplylimit) with no army selected: case 0x10 of FUN_1412f0b40. Each
	// province's supply limit for the player (FUN_1409fbce0, whole: FUN_1400cfcd0) over the lowest and highest outside
	// impassable provinces gives t on FUN_141513bf0's ramp 141fd5538 (0.85, 0.2, 0.2) - 141fd55a8 (0.85, 0.85, 0.2) -
	// 141fd5618 (0.2, 0.85, 0.2). Impassable provinces 141fd5df8 (0.37); sea provinces take a colour of their own (kept).
	// Mercator takes the range over land provinces only. Not done: the branch for a selected army (the first of the
	// player's selection), which compares each province's supply with the army's size (attrition red / yellow / green).
	uint32_t supply_color(float t) const {
		struct rgbf { float r, g, b; };
		const rgbf red{0.85f, 0.2f, 0.2f}, yellow{0.85f, 0.85f, 0.2f}, green{0.2f, 0.85f, 0.2f};
		const auto blend = [](rgbf a, rgbf b, float u) { return rgbf{a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u}; };
		t = std::clamp(t, 0.f, 1.f);
		const auto c = t >= .5f ? blend(yellow, green, (t - .5f) * 2.f) : blend(red, yellow, t * 2.f);
		return eu4_float_color(c.r, c.g, c.b);
	}
	// EU4's states and territories map mode (button GFX_mapmode_states_territories): case 0x23 of FUN_1412f0b40. The
	// player's (FUN_140904a40) provinces: a state (province +0x2e0 set, FUN_1400987a0) in its capital's area (+0x28 ->
	// +0x40, FUN_1400987c0, the area the peace texts name as STATE) 141fd5618 (0.2, 0.85, 0.2); another state that green
	// scaled by 0.5 (FUN_1413065d0); a territory (no state, FUN_1400987b0) 141fd55a8 (0.85, 0.85, 0.2). All else grey 0.5.
	uint32_t state_color(size_t id) const {
		auto const& catalog = data.catalog;
		const unsigned player = frontend.playing_country();
		if(!player || id >= catalog.owners.size() || catalog.owners[id] != player || id >= catalog.province_profiles.size() || player >= catalog.countries.size())
			return eu4_float_color(0.5f, 0.5f, 0.5f);
		auto const& area = catalog.province_profiles[id].area_key;
		if(!catalog.states.contains(area + "|" + std::to_string(player))) return eu4_float_color(0.85f, 0.85f, 0.2f);
		const auto capital = catalog.countries[player].capital;
		const bool capital_area = capital && capital < catalog.province_profiles.size() && catalog.province_profiles[capital].area_key == area;
		return capital_area ? eu4_float_color(0.2f, 0.85f, 0.2f) : eu4_float_color(0.1f, 0.425f, 0.1f);
	}
	// EU4's trade value map mode (button GFX_mapmode_trade_value): case 0x38 of FUN_1412f0b40, body 0x1412f9241. A land
	// province's trade value v (FUN_140a13fd0, province_trade_value): under 2.5 (141dc1764) (0.9, 0, 0); under 5 (0.5, 0, 0);
	// under 10 (0.9, 0.9, 0); else (0, 0.24 + 0.75 x min(1, v / 100), 0). Impassable 0.37. Not drawn: (0, 0, 0.85) for a
	// province whose trade good (+0x458) has the flag at +0x80 (FUN_140099d40), not identified.
	uint32_t trade_value_color(double v) const {
		if(v < 2.5) return eu4_float_color(0.9f, 0.f, 0.f);
		if(v < 5.0) return eu4_float_color(0.5f, 0.f, 0.f);
		if(v < 10.0) return eu4_float_color(0.9f, 0.9f, 0.f);
		return eu4_float_color(0.f, 0.24f + 0.75f * float(std::min(1.0, v / 100.0)), 0.f);
	}
	// EU4's rivals map mode (button GFX_mapmode_rivals): case 0x35 of FUN_1412f0b40, body 0x1412f7ac9. By the province
	// owner against the player (FUN_140904a40): the player (0.1, 0.46, 0.1); one in the player's rivals (+0x2248,
	// FUN_1403d2d00) that also has the player in its list +0x2218 (FUN_140385d00) (1, 0.5, 0), else (1, 0, 0); one only
	// rivalling the player (1, 1, 0); others grey 0.5. Mercator reads +0x2218 as the owner rivalling the player (the
	// rivals that name the player); the rule-side notes call it the second rival-candidate list.
	uint32_t rival_color(unsigned owner) const {
		auto const& catalog = data.catalog;
		const unsigned player = frontend.playing_country();
		if(!player || !owner || player >= catalog.countries.size() || owner >= catalog.countries.size()) return eu4_float_color(0.5f, 0.5f, 0.5f);
		if(owner == player) return eu4_float_color(0.1f, 0.46f, 0.1f);
		const auto has = [](auto const& list, unsigned tag) { return std::ranges::any_of(list, [tag](auto const& r) { return r.first == tag; }); };
		const bool mine = has(catalog.countries[player].rivals, owner), theirs = has(catalog.countries[owner].rivals, player);
		if(mine) return theirs ? eu4_float_color(1.f, 0.5f, 0.f) : eu4_float_color(1.f, 0.f, 0.f);
		return theirs ? eu4_float_color(1.f, 1.f, 0.f) : eu4_float_color(0.5f, 0.5f, 0.5f);
	}
	// EU4's truce map mode (button GFX_mapmode_truce): case 9 of FUN_1412f0b40, body 0x1412f77ce. The player (0, 0, 1); a
	// country whose relation with the player holds a truce (FUN_140099d20): the days left d, t = min(d, N) / N with N
	// NDiplomacy MAX_NUM_YEAR_OF_TRUCE_FOR_MAPMODE (14233e934) in days, colour TRUCE_LENGTH_MIN (14233e930 / 92c / 928)
	// + (TRUCE_LENGTH_MAX (924 / 940 / 93c) - MIN) x t; others grey 0.5.
	uint32_t truce_color(unsigned owner) const {
		auto const& catalog = data.catalog;
		const unsigned player = frontend.playing_country();
		if(!player || !owner) return eu4_float_color(0.5f, 0.5f, 0.5f);
		if(owner == player) return eu4_float_color(0.f, 0.f, 1.f);
		int left = -1;
		for(auto const& t : catalog.truces)
			if(((t.first == player && t.second == owner) || (t.first == owner && t.second == player)) && t.until > catalog.today) left = std::max(left, int(t.until) - int(catalog.today));
		if(left < 0) return eu4_float_color(0.5f, 0.5f, 0.5f);
		auto const& d = catalog.defines;
		const float span = float(d.get("NGraphics.MAX_NUM_YEAR_OF_TRUCE_FOR_MAPMODE", 15.0) * 365.0);
		const float t = span > 0.f ? std::min(float(left), span) / span : 0.f;
		const auto lerp = [&](char const* min, char const* max, double a, double b) { return float(d.get(min, a) + (d.get(max, b) - d.get(min, a)) * t); };
		return eu4_float_color(lerp("NGraphics.TRUCE_LENGTH_MIN_R", "NGraphics.TRUCE_LENGTH_MAX_R", 1.0, 1.0),
			lerp("NGraphics.TRUCE_LENGTH_MIN_G", "NGraphics.TRUCE_LENGTH_MAX_G", 0.75, 0.0), lerp("NGraphics.TRUCE_LENGTH_MIN_B", "NGraphics.TRUCE_LENGTH_MAX_B", 0.0, 0.0));
	}
	// EU4's opinion map mode (button GFX_mapmode_opinion): case 7 of FUN_1412f0b40, body 0x1412f6f68. The player (0, 0, 1);
	// another owner by o, its opinion of the player (the owner's cached opinions, country +0x2380, at the player's index;
	// a UI toggle, the vtable +0x40 check on 0x1423494e8, swaps in the player's opinion of the owner: not done): k = 1 -
	// |o| x 0.005 (141dc14e8); o > 0 (k, 1, 0), else (1, k, 0). Mercator takes the middle of preview_opinion_range.
	uint32_t opinion_color(unsigned owner, std::vector<std::vector<uint16_t>> const* owned = nullptr) const {
		auto const& catalog = data.catalog;
		const unsigned player = frontend.playing_country();
		if(!player || !owner) return eu4_float_color(0.5f, 0.5f, 0.5f);
		if(owner == player) return eu4_float_color(0.f, 0.f, 1.f);
		const auto range = preview_opinion_range(catalog, owner, player, owned);
		const float o = range ? float(int((range->first + range->second) / 2.0)) : 0.f;
		const float k = 1.f - std::abs(o) * 0.005f;
		return o > 0.f ? eu4_float_color(k, 1.f, 0.f) : eu4_float_color(1.f, k, 0.f);
	}
	// EU4's great powers map mode (button GFX_mapmode_great_powers): case 0x3e of FUN_1412f0b40, body 0x1412f4184. The
	// province owner, or its overlord (FUN_14009a3b0) when it has one: a great power (FUN_1403f7450, country +0x288f)
	// takes its map colour (FUN_140281290); others grey 0.5, impassable 0.37. Not done: a great power on the list at
	// gamestate +0x1e58 +0x28 (FUN_1403f7490, tag and int entries, not identified) stays grey.
	uint32_t great_power_color(size_t id) const {
		auto const& catalog = data.catalog;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		unsigned c = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(c && c < catalog.countries.size() && catalog.countries[c].overlord) c = catalog.countries[c].overlord;
		if(!c || c >= catalog.countries.size() || std::ranges::find(catalog.great_powers, c) == catalog.great_powers.end()) return eu4_float_color(0.5f, 0.5f, 0.5f);
		return catalog.countries[c].color | 0xff000000u;
	}
	// EU4's government map mode (button GFX_mapmode_government): case 0x1f of FUN_1412f0b40. An owned province takes its
	// owner's government (FUN_140405800) colour (FUN_140099df0: common/governments `color`); unowned grey 0.5, impassable
	// 0.37.
	uint32_t government_color(size_t id) const {
		auto const& catalog = data.catalog;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const unsigned owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(!owner || owner >= catalog.countries.size()) return eu4_float_color(0.5f, 0.5f, 0.5f);
		const auto found = catalog.government_colors.find(catalog.countries[owner].government_key);
		if(found == catalog.government_colors.end()) return eu4_float_color(0.5f, 0.5f, 0.5f);
		return eu4_float_color(found->second[0] / 255.f, found->second[1] / 255.f, found->second[2] / 255.f);
	}
	// EU4's accepted cultures map mode (button GFX_mapmode_acceptedcultures): case 0x13 of FUN_1412f0b40, writing bytes. A
	// province of the player (FUN_140763810): its culture (+0x440) the player's primary (+0x1228) (42, 224, 12); accepted
	// (FUN_1402fc3e0) (25, 80, 16); of the primary's group (FUN_14009b320) (215, 215, 20); else (213, 17, 17), or
	// (213, 112, 6) with a province action of type 7 in its list (+0x4d8, FUN_140a1b8d0; taken to be a culture
	// conversion, which Mercator does not model). Others (127, 127, 127); impassable 0.37.
	uint32_t accepted_culture_color(size_t id) const {
		auto const& catalog = data.catalog;
		const auto rgb = [&](int r, int g, int b) { return eu4_float_color(r / 255.f, g / 255.f, b / 255.f); };
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const unsigned player = frontend.playing_country();
		if(!player || id >= catalog.owners.size() || catalog.owners[id] != player || id >= catalog.province_profiles.size()) return rgb(127, 127, 127);
		auto const& c = catalog.countries[player];
		auto const& culture = catalog.province_profiles[id].culture_key;
		if(culture == c.culture_key) return rgb(42, 224, 12);
		if(std::ranges::find(c.accepted_culture_keys, culture) != c.accepted_culture_keys.end()) return rgb(25, 80, 16);
		if(!culture.empty() && catalog.culture_group_of(culture) == catalog.culture_group_of(c.culture_key)) return rgb(215, 215, 20);
		return rgb(213, 17, 17);
	}
	// EU4's overseas map mode (button 30, case 0x1e): every land province against the player (FUN_140904a40) by
	// FUN_1409facc0(province, player, 1): overseas NMacroBuildColors CANNOT_BUILD (200, 25, 15), otherwise CAN_BUILD
	// (65, 165, 65), divided by 255; impassable 0.37 (0x141fd5df8).
	uint32_t overseas_color(size_t id) const {
		auto const& catalog = data.catalog;
		auto const& d = catalog.defines;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const unsigned player = frontend.playing_country();
		const bool distant = player && preview_province_far_overseas(catalog, uint16_t(id), player);
		const char* group = distant ? "NMacroBuildColors.CANNOT_BUILD_" : "NMacroBuildColors.CAN_BUILD_";
		const auto channel = [&](char const* c, double fallback) { return float(d.get(std::string(group) + c, fallback) / 255.0); };
		return distant ? eu4_float_color(channel("R", 200), channel("G", 25), channel("B", 15)) : eu4_float_color(channel("R", 65), channel("G", 165), channel("B", 65));
	}
	// EU4's military access map mode (button 6, case 6): land provinces against the player. Owned by the player or by a
	// country whose overlord (FUN_14040eac0, +0x18f0) is the player: 141fd6a88 (0.1, 0.66, 0.1). Otherwise, through the
	// player's relation entries (+0x1510) with the owner and the controller: one in the entry's access list (+0xb0,
	// FUN_140a68ff0) 141fd7228 (0.05, 0.344, 0.05); passage by FUN_14028b220(entry, 1, 0, 0) - at war (+0x50, ATWAR_ACCESS),
	// the overlord, empire and colony rules - 141fd7538 (1, 0.8, 0.3); else 141fd67f8 grey 0.5; impassable 0.37.
	// Mercator models no military access agreements, so the dark green never shows; of the passage rules it applies war
	// with the owner or controller and the player's own overlord.
	// EU4's great projects map mode (button GFX_mapmode_great_projects): case 70 of FUN_1412f0b40, body 0x1412f60c0. Each
	// province starts grey 141fd54c8 (0.5); one with great projects sums tier + 1 over them (the tier byte, FUN_1401163e0)
	// = n, and sets blue (FUN_141513ad0) and red (FUN_141513a50) to 0.2 (141dc1540) and green (FUN_141513a90) to
	// n / 10 (141dc181c) + 0.5 (141d99d94), clamped to 0..1. Every province, owned or not. (Its other branch, a prosperous
	// state's green 141fd5618, only runs when the sum is 0, which a project cannot give.)
	uint32_t great_projects_color(size_t id) const {
		auto const& catalog = data.catalog;
		int n = 0;
		if(id < catalog.province_profiles.size())
			for(auto const& [key, tier] : catalog.province_profiles[id].great_projects) n += tier + 1;
		if(n <= 0) return eu4_float_color(0.5f, 0.5f, 0.5f);
		return eu4_float_color(0.2f, std::clamp(float(n) / 10.f + 0.5f, 0.f, 1.f), 0.2f);
	}
	uint32_t military_access_color(size_t id) const {
		auto const& catalog = data.catalog;
		if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) return eu4_float_color(0.37f, 0.37f, 0.37f);
		const unsigned player = frontend.playing_country();
		const unsigned owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
		if(!player || !owner) return eu4_float_color(0.5f, 0.5f, 0.5f);
		if(owner == player || catalog.countries[owner].overlord == player) return eu4_float_color(0.1f, 0.66f, 0.1f);
		const unsigned controller = id < catalog.controllers.size() && catalog.controllers[id] ? catalog.controllers[id] : owner;
		const auto passage = [&](unsigned c) { return preview_at_war(catalog, player, c) || catalog.countries[player].overlord == c; };
		if(passage(owner) || passage(controller)) return eu4_float_color(1.f, 0.8f, 0.3f);
		return eu4_float_color(0.5f, 0.5f, 0.5f);
	}
	// Rebuilt when the selected country or the day changes, or an ownership change marks it dirty.
	unsigned relations_key_country = 0;
	int relations_key_day = INT_MIN;
	bool relations_dirty = true;
	void refresh_relations_map(bool force = false) {
		if(data.synthetic || (map_mode != preview_map_mode::relations && map_mode != preview_map_mode::coalition &&
			map_mode != preview_map_mode::institutions && map_mode != preview_map_mode::dynasty && map_mode != preview_map_mode::devastation &&
			map_mode != preview_map_mode::local_autonomy && map_mode != preview_map_mode::fort_level && map_mode != preview_map_mode::unrest &&
			map_mode != preview_map_mode::supply_limit && map_mode != preview_map_mode::states &&
			map_mode != preview_map_mode::manpower && map_mode != preview_map_mode::trade_value && map_mode != preview_map_mode::rivals &&
			map_mode != preview_map_mode::truce && map_mode != preview_map_mode::opinion &&
			map_mode != preview_map_mode::great_powers && map_mode != preview_map_mode::government && map_mode != preview_map_mode::accepted_cultures && map_mode != preview_map_mode::overseas && map_mode != preview_map_mode::military_access &&
			map_mode != preview_map_mode::great_projects)) return;
		auto& catalog = data.catalog;
		const auto focus = relations_country();
		if(!force && !relations_dirty && focus == relations_key_country && int(catalog.today) == relations_key_day) return;
		relations_key_country = focus;
		relations_key_day = int(catalog.today);
		relations_dirty = false;
		const bool coalition = map_mode == preview_map_mode::coalition;
		auto& colors = catalog.palettes[unsigned(map_mode) - 2];
		std::vector<uint32_t> stripes(catalog.occupation_colors.size(), 0u);
		// The supply limit mode's range: the lowest and highest whole supply limit over the land provinces.
		int supply_low = 1000, supply_high = -1;
		std::vector<int> supply;
		if(map_mode == preview_map_mode::supply_limit) {
			supply.assign(catalog.owners.size(), 0);
			for(size_t id = 1; id < supply.size() && id < catalog.province_profiles.size(); ++id) {
				if(catalog.province_profiles[id].kind != preview_province_kind::land) continue;
				supply[id] = int(preview_supply_limit(catalog, uint16_t(id), frontend.playing_country()));
				supply_low = std::min(supply_low, supply[id]);
				supply_high = std::max(supply_high, supply[id]);
			}
		}
		// The opinion mode's colour per owner, computed once.
		std::vector<uint32_t> opinion_colors;
		if(map_mode == preview_map_mode::opinion) {
			std::vector<std::vector<uint16_t>> owned(catalog.countries.size());
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
				if(catalog.owners[p] && catalog.owners[p] < owned.size()) owned[catalog.owners[p]].push_back(uint16_t(p));
			opinion_colors.assign(catalog.countries.size(), eu4_float_color(0.5f, 0.5f, 0.5f));
			for(unsigned c = 1; c < catalog.countries.size(); ++c) if(!owned[c].empty()) opinion_colors[c] = opinion_color(c, &owned);
		}
		for(size_t id = 1; id < catalog.owners.size() && id < colors.size(); ++id) {
			if(map_mode == preview_map_mode::opinion) {
				if(catalog.owners[id] && catalog.owners[id] < opinion_colors.size()) colors[id] = opinion_colors[catalog.owners[id]];
				continue;
			}
			// EU4's manpower map mode (button GFX_mapmode_manpower): case 0x37 of FUN_1412f0b40, body 0x1412f8ca0. A land
			// province's manpower (FUN_140a0b740, thousands) / 5 (141dc17f4) on FUN_141513bf0's red-yellow-green ramp;
			// impassable 0.37. Not done: with a selection of kind 2 the mode keeps only that selection's owner's provinces.
			if(map_mode == preview_map_mode::manpower) {
				if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) colors[id] = eu4_float_color(0.37f, 0.37f, 0.37f);
				else if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::land)
					colors[id] = supply_color(float((id < catalog.province_manpower.size() && catalog.owners[id] ? catalog.province_manpower[id] : 0.0) / 1000.0 / 5.0));
				continue;
			}
			if(map_mode == preview_map_mode::trade_value) {
				if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) colors[id] = eu4_float_color(0.37f, 0.37f, 0.37f);
				else if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::land)
					colors[id] = trade_value_color(id < catalog.province_trade_value.size() ? catalog.province_trade_value[id] : 0.0);
				continue;
			}
			if(map_mode == preview_map_mode::supply_limit) {
				if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::impassable) colors[id] = eu4_float_color(0.37f, 0.37f, 0.37f);
				else if(id < catalog.province_profiles.size() && catalog.province_profiles[id].kind == preview_province_kind::land)
					colors[id] = supply_color(supply_high > supply_low ? float(supply[id] - supply_low) / float(supply_high - supply_low) : 0.f);
				continue;
			}
			if(map_mode == preview_map_mode::great_projects) {
				if(id >= catalog.water_province.size() || !catalog.water_province[id]) colors[id] = great_projects_color(id);
				continue;
			}
			if(!catalog.owners[id]) continue;
			if(map_mode == preview_map_mode::institutions) {
				colors[id] = institutions_color(id);
				if(id < stripes.size()) stripes[id] = institutions_stripe(id);
				continue;
			}
			if(map_mode == preview_map_mode::dynasty) { colors[id] = dynasty_color(id); continue; }
			if(map_mode == preview_map_mode::devastation) { colors[id] = devastation_color(id); continue; }
			if(map_mode == preview_map_mode::local_autonomy) { colors[id] = autonomy_color(id); continue; }
			if(map_mode == preview_map_mode::fort_level) { colors[id] = fort_color(id); continue; }
			if(map_mode == preview_map_mode::unrest) { colors[id] = unrest_color(id); continue; }
			if(map_mode == preview_map_mode::states) { colors[id] = state_color(id); continue; }
			if(map_mode == preview_map_mode::rivals) { colors[id] = rival_color(catalog.owners[id]); continue; }
			if(map_mode == preview_map_mode::great_powers) { colors[id] = great_power_color(id); continue; }
			if(map_mode == preview_map_mode::government) { colors[id] = government_color(id); continue; }
			if(map_mode == preview_map_mode::accepted_cultures) { colors[id] = accepted_culture_color(id); continue; }
			if(map_mode == preview_map_mode::overseas) { colors[id] = overseas_color(id); continue; }
			if(map_mode == preview_map_mode::military_access) { colors[id] = military_access_color(id); continue; }
			if(map_mode == preview_map_mode::truce) { colors[id] = truce_color(catalog.owners[id]); continue; }
			colors[id] = !focus ? eu4_float_color(0.5f, 0.5f, 0.5f) : coalition ? coalition_color(id, focus) : relations_color(id, focus);
			if(focus && !coalition && id < stripes.size()) stripes[id] = relations_stripe(id, focus);
			if(focus && coalition && id < stripes.size()) stripes[id] = coalition_stripe(id, focus);
		}
		auto& raster = state.map_state.map_data;
		raster.gen_prov_color_texture(palette, colors);
		if(occupation_palette) raster.gen_prov_color_texture(occupation_palette, stripes);
	}
	// EU4's fog of war for the player (FUN_1408275e0, run whenever the player's sight may change). A country shares its
	// sight with the player (FUN_1403bb250) when they fight on the same side of a war (relation +0x1c), are allied
	// (+0x80) or one is the other's subject (+0x128), or, failing those, through its overlord's sight (+0x18f0, unless
	// the subject type is one FUN_1402f1c90 excludes). Not modelled: the +0x2a8 relation, the timed grants at country
	// +0x238, the war-partner list at +0x1a30 and the province modifiers 0x28c6 / 0x3915; none applies on day zero.
	bool fights_alongside(unsigned a, unsigned b) const {
		for(auto const& w : data.catalog.wars) {
			const auto has = [](auto const& side, unsigned c) { return std::ranges::find(side, c) != side.end(); };
			if((has(w.attackers, a) && has(w.attackers, b)) || (has(w.defenders, a) && has(w.defenders, b))) return true;
		}
		return false;
	}
	bool shares_sight(unsigned from, unsigned player, int depth = 0) const {
		auto const& countries = data.catalog.countries;
		if(!from || from >= countries.size() || player >= countries.size() || depth > 8) return false;
		if(from == player) return true;
		auto const& c = countries[from];
		if(fights_alongside(from, player)) return true;
		if(std::ranges::find(c.allies, player) != c.allies.end()) return true;
		if(c.overlord == player || countries[player].overlord == from) return true;
		return c.overlord && shares_sight(c.overlord, player, depth + 1);
	}
	// Every province starts fogged. The player's owned or controlled provinces clear with their neighbours (province
	// +0x168); a province whose owner or controller shares sight clears alone; the armies and fleets of the player and
	// of countries sharing sight clear their province and its neighbours.
	std::vector<preview_visibility> player_fog(unsigned player) const {
		auto const& catalog = data.catalog;
		std::vector<preview_visibility> fog(data.colors.size(), preview_visibility::unobserved);
		if(!fog.empty()) fog[0] = preview_visibility::visible;
		const auto clear = [&](size_t id, bool around) {
			if(id >= fog.size()) return;
			fog[id] = preview_visibility::visible;
			if(around && id < catalog.sight_neighbors.size())
				for(const auto q : catalog.sight_neighbors[id]) if(q < fog.size()) fog[q] = preview_visibility::visible;
		};
		std::vector<int8_t> sharing(catalog.countries.size(), -1);
		const auto shares = [&](unsigned c) {
			if(c >= sharing.size()) return false;
			if(sharing[c] < 0) sharing[c] = int8_t(shares_sight(c, player));
			return sharing[c] != 0;
		};
		for(size_t id = 1; id < fog.size(); ++id) {
			const auto owner = id < catalog.owners.size() ? catalog.owners[id] : 0u;
			const auto controller = id < catalog.controllers.size() && catalog.controllers[id] ? catalog.controllers[id] : owner;
			if(owner == player || controller == player) clear(id, true);
			else if(shares(owner) || shares(controller)) clear(id, false);
		}
		for(auto const& army : catalog.armies)
			if(!army.units.empty() && shares(army.owner)) clear(army.location, true);
		return fog;
	}
	unsigned fog_key_player = 0;
	int fog_key_day = INT_MIN;
	void refresh_player_fog() {
		if(data.synthetic) return;
		const auto player = frontend.active ? frontend.playing_country() : 0u;
		if(player == fog_key_player && int(data.catalog.today) == fog_key_day) return;
		fog_key_player = player;
		fog_key_day = int(data.catalog.today);
		if(!player) { set_visibility(0, {}); return; }
		const auto fog = player_fog(player);
		set_visibility(player, fog);
	}
		// EU4's peace map mode while the peace window is open: the player's side dark green, the enemy provinces the peace
	// would take light green, the enemy side red (its provinces the peace cannot take dark red), everyone else grey.
	// Colours fitted so the shaded map matches EU4 screenshots of the mode (rendered dark green 48,82,52, light green
	// 77,143,83, red 130,68,84); closing the window restores the current map mode.
	unsigned peace_map_target = 0;
	std::vector<uint16_t> peace_map_selection;
	void refresh_peace_map(bool force = false) {
		if(data.synthetic) return;
		const unsigned target = frontend.peace_target, player = frontend.playing_country();
		if(target == peace_map_target && frontend.peace_selected == peace_map_selection && !force) return;
		peace_map_target = target;
		peace_map_selection = frontend.peace_selected;
		auto& catalog = data.catalog;
		auto& raster = state.map_state.map_data;
		if(!target || !player) {
			raster.gen_prov_color_texture(palette,
				diagnostic_mode() ? catalog.palettes[unsigned(map_mode) - 2] : catalog.political_colors);
			return;
		}
		std::vector<unsigned> ours{player}, theirs{target};
		preview_catalog::war const* current = nullptr;
		bool attacking = false;
		for(auto const& war : catalog.wars) {
			const bool a = std::ranges::find(war.attackers, player) != war.attackers.end() && std::ranges::find(war.defenders, target) != war.defenders.end();
			const bool d = std::ranges::find(war.defenders, player) != war.defenders.end() && std::ranges::find(war.attackers, target) != war.attackers.end();
			if(a || d) { current = &war; attacking = a; ours = a ? war.attackers : war.defenders; theirs = a ? war.defenders : war.attackers; break; }
		}
		std::vector<uint8_t> taken(catalog.owners.size());
		(void)attacking;
		if(current) for(const auto p : frontend.peace_selected) if(p < taken.size()) taken[p] = 1; // the ticked provinces
		std::vector<uint32_t> colors(catalog.political_colors.size(), rgb(92, 92, 96));
		for(size_t p = 1; p < colors.size() && p < catalog.owners.size(); ++p) {
			const auto owner = catalog.owners[p];
			if(!owner) { colors[p] = catalog.political_colors[p]; continue; }
			const auto on = [&](std::vector<unsigned> const& side) { return std::ranges::find(side, owner) != side.end(); };
			if(taken[p]) colors[p] = rgb(77, 240, 69);
			else if(on(ours)) colors[p] = rgb(44, 131, 46);
			else if(on(theirs)) colors[p] = owner == target ? rgb(176, 59, 70) : rgb(168, 56, 66);
		}
		raster.gen_prov_color_texture(palette, colors);
	}
	void switch_map_mode() {
		select_map_mode(terrain ? preview_map_mode::political : preview_map_mode::terrain);
	}
	void choose_map_mode() {
		if(data.synthetic) return;
		const auto menu = CreatePopupMenu();
		if(!menu) return;
		for(unsigned i = 0; i < preview_map_mode_names.size(); ++i) {
			const unsigned state_flag = (i == unsigned(map_mode) ? MF_CHECKED : 0u) |
				(i == unsigned(preview_map_mode::terrain) && !terrain_available() ? MF_GRAYED : 0u);
			AppendMenuW(menu, MF_STRING | state_flag, i + 1, preview_map_mode_names[i]);
		}
		RECT button{};
		GetWindowRect(controls.map_mode, &button);
		const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, button.left, button.top,
			0, hwnd, nullptr);
		DestroyMenu(menu);
		if(choice >= 1 && unsigned(choice) <= preview_map_mode_names.size()) select_map_mode(preview_map_mode(choice - 1));
	}
	void advance_visuals(preview_clock::duration delta) {
		visibility.advance(delta);
		ease_zoom(std::chrono::duration<float>(delta).count());
		// Names fade linearly at 1.0 per second (FUN_1410a59a0 steps its fades by the frame time, +0x1658, which
		// FUN_1408137c0 smooths over ten frames and caps at 0.5 s; the fades are clamped to [0, 1], DAT_141dc1604).
		const float step = std::min(std::chrono::duration<float>(delta).count(), .5f);
		if(!ease_name_fades) {
			country_name_fade = country_name_target;
			province_name_fade = province_name_target;
			fog_fade = fog_target;
		}
		const auto approach = [step](float fade, float target) {
			return fade < target ? std::min(fade + step, target) : std::max(fade - step, target);
		};
		country_name_fade = approach(country_name_fade, country_name_target);
		province_name_fade = approach(province_name_fade, province_name_target);
		fog_fade = approach(fog_fade, fog_target);
		ease_name_fades = true;
		clear_hidden_selection();
		const float progress = float(delta.count()) / 180000.f;
		terrain_mix = std::clamp(terrain_mix + (terrain ? progress : -progress), 0.f, 1.f);
	}
	void set_visual_time(std::chrono::steady_clock::duration elapsed) {
		wave_time = std::chrono::duration<float>(elapsed).count();
	}
	void use_calendar() {
		clock.pause(clock.running);
		calendar_status = L"";
		update_label();
	}
	void change_speed(int step) {
		const auto speed = unsigned(std::clamp(int(clock.speed) + step, 1, int(preview_clock::max_speed)));
		if(clock.speed == speed) return;
		clock.set_speed(speed);
		calendar_status = L"";
		update_label();
	}
	bool write_preview(std::filesystem::path const& path) const {
		if(path.empty()) return false;
		auto temporary = path;
		temporary += std::to_wstring(GetCurrentProcessId()) + L".tmp";
		std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
		stream << "mercator-world-preview 1 14441111 " << state.current_date.to_raw_value() << ' '
			<< (country ? data.catalog.countries.at(country).tag : "-") << ' ' << clock.speed << '\n';
		stream.close();
		if(stream && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			return true;
		DeleteFileW(temporary.c_str());
		return false;
	}
	bool read_preview(std::filesystem::path const& path) {
		if(path.empty()) return false;
		std::error_code error;
		if(std::filesystem::file_size(path, error) > 256 || error) return false;
		std::ifstream stream(path, std::ios::binary);
		std::string magic, tag;
		unsigned version = 0, scenario = 0, day = 0, speed = 0;
		if(!(stream >> magic >> version >> scenario >> day >> tag >> speed) || magic != "mercator-world-preview" ||
				version != 1 || scenario != 14441111 || day < 1 || day > max_module_days || speed < 1 ||
				speed > preview_clock::max_speed)
			return false;
		stream >> std::ws;
		if(!stream.eof()) return false;
		const auto match = std::find_if(data.catalog.countries.begin() + 1, data.catalog.countries.end(),
			[&](auto const& entry) { return entry.tag == tag && entry.owned != 0; });
		if(tag != "-" && match == data.catalog.countries.end()) return false;
		state.current_date = sys::date(sys::date::value_base_t(day - 1));
		clock.pause(true);
		clock.set_speed(speed);
		selected = 0;
		state.map_state.set_selected_province({});
		choose_country(tag == "-" ? 0u : unsigned(match - data.catalog.countries.begin()));
		return true;
	}
	void save_preview_state() {
		calendar_status = write_preview(preview_save) ? L" | Preview saved" : L" | Could not save preview";
		update_label();
	}
	void load_preview_state() {
		calendar_status = read_preview(preview_save) ? L" | Preview loaded" : L" | Could not load preview";
		update_label();
	}

	void remember() {
		data.save.resize(sys::sizeof_save_section(state));
		sys::write_save_section(data.save.data(), state);
	}
	void restore() {
		if(!data.save.empty()) sys::read_save_section(data.save.data(), data.save.data() + data.save.size(), state);
		update_label();
	}

	GLuint load_preview_dds(std::filesystem::path const& path, uint32_t& texture_width, uint32_t& texture_height, int flags = 0) {
		if(path.empty()) return 0;
		std::error_code error;
		const auto size = std::filesystem::file_size(path, error);
		if(error || size < 128 || size > 64 * 1024 * 1024) return 0;
		std::vector<unsigned char> bytes(static_cast<size_t>(size));
		std::ifstream input(path, std::ios::binary);
		if(!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return 0;
		return ogl::SOIL_direct_load_DDS_from_memory(bytes.data(), uint32_t(bytes.size()), texture_width, texture_height, flags);
	}
	GLuint load_map_dds(wchar_t const* name) {
		uint32_t texture_width = 0, texture_height = 0;
		const auto texture = load_preview_dds(data.catalog.asset(std::filesystem::path(L"map/terrain") / name), texture_width, texture_height);
		if(texture) {
			GLint mip_width = 0;
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 1, GL_TEXTURE_WIDTH, &mip_width);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip_width > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		}
		return texture;
	}
	void load_surface_noise() {
		if(snow_noise || data.synthetic) return;
		snow_noise = load_map_dds(L"Fogofwar.dds");
		if(snow_noise) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	}
	void load_seasonal_materials(std::vector<unsigned char> const* terrain_pixels = nullptr) {
		if(!data.catalog.seasons.loaded) return;
		constexpr std::array colormaps{L"colormap_winter.dds", L"colormap_spring.dds", L"colormap_summer.dds", L"colormap_autumn.dds"};
		for(unsigned i = 0; i < colormaps.size(); ++i)
			if(i != unsigned(preview_season::summer)) seasonal_palettes[i] = load_map_dds(colormaps[i]);

		const auto& raster = state.map_state.map_data;
		if(!relief.depth_texture() || !ground_textures[0]) return;
		std::span<const uint8_t> snow_terrain;
		if(terrain_pixels && terrain_pixels->size() == raster.province_id_map.size()) snow_terrain = *terrain_pixels;
		const auto field = build_preview_winter_field(raster.size_x, raster.size_y, raster.province_id_map,
			data.catalog.winter_zones, lighting.winter_strength, snow_terrain);
		if(field.pixels.empty()) return;
		load_surface_noise();
		if(!snow_noise) return;
		glGenTextures(1, &winter_field);
		glBindTexture(GL_TEXTURE_2D, winter_field);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, GLsizei(field.width), GLsizei(field.height), 0, GL_RG, GL_UNSIGNED_BYTE, field.pixels.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	}

	void read_small_dds(std::filesystem::path const& path, std::vector<unsigned char>& pixels, uint32_t& w, uint32_t& h) {
		const auto texture = load_preview_dds(path, w, h);
		if(!texture) return;
		if(w && h && w <= 256 && h <= 256) {
			pixels.resize(size_t(w) * h * 4);
			glBindTexture(GL_TEXTURE_2D, texture);
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		}
		glDeleteTextures(1, &texture);
	}
	// Owner flags for the flag map item: every owning country's flag (gfx/flags TGA) reduced to a 64-pixel cell of
	// one atlas. Each cell's UVs are inset half a texel so bilinear sampling does not bleed into neighbours.
	void build_flag_atlas() {
		constexpr int cell = 64;
		auto const& catalog = data.catalog;
		std::vector<unsigned> owners;
		for(unsigned id = 1; id < catalog.countries.size(); ++id)
			if(catalog.countries[id].owned && !catalog.countries[id].flag.empty()) owners.push_back(id);
		if(owners.empty()) return;
		const int columns = int(std::ceil(std::sqrt(double(owners.size()))));
		const int size = columns * cell;
		std::vector<unsigned char> pixels(size_t(size) * size * 4, 0);
		std::vector<glm::vec4> cells(catalog.countries.size());
		for(size_t n = 0; n < owners.size(); ++n) {
			const auto path = catalog.asset(catalog.countries[owners[n]].flag);
			std::ifstream input(path, std::ios::binary);
			const std::string bytes{std::istreambuf_iterator<char>(input), {}};
			if(bytes.empty()) continue;
			int w = 0, h = 0, channels = 0;
			std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> source(stbi_load_from_memory(
				reinterpret_cast<stbi_uc const*>(bytes.data()), int(bytes.size()), &w, &h, &channels, 4), stbi_image_free);
			if(!source || w <= 0 || h <= 0) continue;
			const int cx = int(n % size_t(columns)) * cell, cy = int(n / size_t(columns)) * cell;
			for(int y = 0; y < cell; ++y)
				for(int x = 0; x < cell; ++x) {
					// Box filter over the source pixels this cell pixel covers.
					const int x0 = x * w / cell, x1 = std::max(x0 + 1, (x + 1) * w / cell);
					const int y0 = y * h / cell, y1 = std::max(y0 + 1, (y + 1) * h / cell);
					std::array<unsigned, 4> sum{};
					for(int sy = y0; sy < y1; ++sy)
						for(int sx = x0; sx < x1; ++sx)
							for(int c = 0; c < 4; ++c) sum[c] += source.get()[(size_t(sy) * w + sx) * 4 + c];
					const unsigned count = unsigned((x1 - x0) * (y1 - y0));
					for(int c = 0; c < 4; ++c)
						pixels[(size_t(cy + y) * size + cx + x) * 4 + c] = static_cast<unsigned char>(sum[c] / count);
				}
			const float texel = 1.f / float(size);
			cells[owners[n]] = {float(cx) / float(size) + .5f * texel, float(cy) / float(size) + .5f * texel,
				float(cell - 1) / float(size), 1.f};
		}
		GLuint atlas = 0;
		glGenTextures(1, &atlas);
		glBindTexture(GL_TEXTURE_2D, atlas);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		models.set_flags(atlas, std::move(cells));
	}
	// EU4's trade-route arrows (see preview_trade_routes): the traderoute object's textures, wrapped both ways as
	// traderoute.shader's samplers are.
	void load_trade_routes(unsigned map_width, unsigned map_height) {
		auto const& names = data.catalog.trade_route_textures;
		if(data.synthetic || names[0].empty() || data.catalog.trade_route_curves.empty()) return;
		std::array<GLuint, 3> textures{};
		for(size_t i = 0; i < names.size(); ++i) {
			if(names[i].empty()) continue;
			uint32_t w = 0, h = 0;
			textures[i] = load_preview_dds(data.catalog.asset(names[i]), w, h);
			if(!textures[i]) continue;
			glBindTexture(GL_TEXTURE_2D, textures[i]);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		}
		trade_routes.initialize(preview_trade_routes::build(data.catalog.trade_route_curves, data.catalog.trade_positions,
			relief.heights, map_width, map_height), textures[0], textures[1], textures[2]);
		if(trade_routes.program) lighting.bind(trade_routes.program); // CalculateLighting: the object light
		// The movement arrows' textures (interface/arrows.gfx moveArrow, retreatArrow), clamped along and across.
		{
			std::array<GLuint, 3> arrow{};
			const std::array<const wchar_t*, 3> arrow_files{L"gfx/mapitems/movearrow_move.dds", L"gfx/mapitems/movearrow_retreat.dds", L"gfx/mapitems/movearrow_normals.dds"};
			for(size_t i = 0; i < arrow.size(); ++i) {
				uint32_t w = 0, h = 0;
				arrow[i] = load_preview_dds(data.catalog.asset(arrow_files[i]), w, h);
				if(!arrow[i]) continue;
				glBindTexture(GL_TEXTURE_2D, arrow[i]);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			move_arrows.initialize(arrow[0], arrow[1], arrow[2]);
			if(move_arrows.program) lighting.bind(move_arrows.program);
		}
		auto const& catalog = data.catalog;
		std::vector<uint16_t> compact_of(catalog.trade_positions.size());
		for(size_t id = 1; id < catalog.source_ids.size(); ++id)
			if(catalog.source_ids[id] < compact_of.size()) compact_of[catalog.source_ids[id]] = uint16_t(id);
		trade_boats.speed = camera_settings.trade_goods_speed;
		trade_boats.rotate_speed = camera_settings.trade_goods_rotate_speed;
		trade_boats.build(catalog, relief.heights, map_width, map_height, compact_of, [&](uint16_t id) {
			return id < catalog.owners.size() && catalog.owners[id] < catalog.countries.size() ? catalog.owners[id] : 0u;
		});
	}
	// EU4 draws no armies, fleets or unit counters in the trade and trade goods map modes. Measured, not traced: in the
	// day-zero map-mode captures (D:/eu4_ui_runs/mm_*.png) the stacks are gone in exactly those two modes and stay in the
	// political, diplomatic, dynasty, religion, coalition, empire, culture and institution modes.
	bool units_hidden_by_map_mode() const {
		// No armies or fleets in the main menu or the country selection lobby (the owner's observation of EU4): only a
		// campaign shows them.
		return map_mode == preview_map_mode::trade || map_mode == preview_map_mode::goods || frontend.in_main_menu() ||
			(frontend.active && !frontend.playing_country());
	}
	// The trade node markers (FUN_14132b650): in the province that is its node's location (node +0xdc), at that
	// province's trade position (+0x414, map/positions.txt's fifth pair), unrotated; the buoy over water ("tradenode") and
	// "tradenode_terrain" over land (the terrain's land bit, +0x228 & 8). They show in the trade map mode (the function's
	// param_5; the map-mode object's +0x58 test, the other way they show, is not traced).
	std::vector<preview_mesh_scene::trade_boat> trade_node_markers;
	std::vector<preview_mesh_scene::trade_boat> build_trade_node_markers() const {
		std::vector<preview_mesh_scene::trade_boat> out;
		auto const& catalog = data.catalog;
		const auto& raster = state.map_state.map_data;
		if(!raster.size_x || !raster.size_y) return out;
		std::vector<uint16_t> compact_of(catalog.trade_positions.size());
		for(size_t id = 1; id < catalog.source_ids.size(); ++id)
			if(catalog.source_ids[id] < compact_of.size()) compact_of[catalog.source_ids[id]] = uint16_t(id);
		for(size_t node = 1; node < catalog.trade_node_location.size(); ++node) {
			const auto original = catalog.trade_node_location[node];
			if(original >= catalog.trade_positions.size() || catalog.trade_positions[original].x < 0.f) continue;
			const auto id = compact_of[original];
			const bool land = !(id < catalog.water_province.size() && catalog.water_province[id]);
			const auto model = catalog.trade_node_models[land ? 1 : 0];
			if(model == UINT_MAX) continue;
			const auto at = catalog.trade_positions[original];
			out.push_back({{at.x / float(raster.size_x), at.y / float(raster.size_y)}, 0.f, model, 0u});
		}
		return out;
	}
	// The trade boats in view: stepped by the frame time, a boat over water or a cart over land (the flag's current owner
	// taken when that changes, FUN_1413f7780), hidden in fog or when the flag's province is undiscovered (FUN_1413f7ee0).
	// From the start, as eu4.exe places them when the map loads: France in 1444 sees 4 of about 1000, which is why EU4's
	// day-zero captures (D:/eu4_ui_runs/mm_*.png) show none in the English Channel.
	std::vector<preview_mesh_scene::trade_boat> visible_trade_boats(unsigned map_width, unsigned map_height) {
		std::vector<preview_mesh_scene::trade_boat> out;
		if(trade_boats.routes.empty() || !map_width || !map_height) return out;
		const float seconds = trade_boats_clock < 0.f ? 0.f : wave_time - trade_boats_clock;
		trade_boats_clock = wave_time;
		trade_boats.step(seconds, relief.heights, map_width, map_height);
		auto const& catalog = data.catalog;
		for(auto& route : trade_boats.routes)
			for(auto& boat : route.boats) {
				glm::vec2 uv{std::fmod(boat.position.x / float(map_width), 1.f), boat.position.z / float(map_height)};
				if(uv.x < 0.f) uv.x += 1.f;
				if(uv.y < 0.f || uv.y >= 1.f) continue;
				const auto under = province_at(uv);
				const int land = under < catalog.water_province.size() && catalog.water_province[under] ? 0 : 1;
				if(land != boat.land) {
					boat.land = land;
					const auto p = boat.flag_province;
					boat.flag_country = p < catalog.owners.size() ? catalog.owners[p] : 0u;
				}
				if(!boat.flag_country) continue;
				if(visibility.active() && (visibility.unseen(under) || visibility.target_unexplored(boat.flag_province))) continue;
				const auto model = catalog.trade_boat_models[size_t(land)];
				if(model == UINT_MAX) continue;
				out.push_back({uv, boat.yaw, model, boat.flag_country});
			}
		return out;
	}
	void load_border_material() {
		// EU4's country border: border5 (two tinted bands with black edges and a clear centre), as in the live view.
		border_last_level = load_border_pair(L"map/terrain/border5.dds", L"map/terrain/border5data.dds", border_material);
		// EU4's other kinds (FUN_1412dbfc0; FUN_1412ddf00 tints only passes 4, 5, 7): sea zones, plain province and shore
		// edges, area edges within a country, and occupied edges (tinted by the controllers).
		constexpr std::array<std::array<wchar_t const*, 2>, 4> kinds{{
			{L"map/terrain/border0.dds", L"map/terrain/border0data.dds"},
			{L"map/terrain/border1.dds", L"map/terrain/border1data.dds"},
			{L"map/terrain/border6.dds", L"map/terrain/border6data.dds"},
			{L"map/terrain/border7.dds", L"map/terrain/border7data.dds"}}};
		for(size_t i = 0; i < kinds.size(); ++i) load_border_pair(kinds[i][0], kinds[i][1], eu4_border_materials[i]);
	}
	std::array<GLint, 2> load_border_pair(wchar_t const* diffuse, wchar_t const* data_name, std::array<GLuint, 2>& material) {
		const std::array names{diffuse, data_name};
		std::array<uint32_t, 2> widths{}, heights{};
		std::array<GLint, 2> last_levels{};
		for(size_t i = 0; i < names.size(); ++i)
			material[i] = load_preview_dds(data.catalog.asset(names[i]), widths[i], heights[i]);
		// The data texture is sampled at the same coordinates whatever its size (border0data is a single texel).
		if(!material[0] || !material[1] || !widths[0] || !heights[0] || !widths[1] || !heights[1] ||
				widths[0] > 256 || heights[0] > 256 || widths[1] > 256 || heights[1] > 256) {
			glDeleteTextures(GLsizei(material.size()), material.data());
			material = {};
			return last_levels;
		}
		for(size_t i = 0; i < names.size(); ++i) {
			glBindTexture(GL_TEXTURE_2D, material[i]);
			const auto levels = std::bit_width(std::max(widths[i], heights[i]));
			GLint last_mip = 0;
			for(GLint mip = 1; mip < GLint(levels); ++mip) {
				GLint w = 0, h = 0;
				glGetTexLevelParameteriv(GL_TEXTURE_2D, mip, GL_TEXTURE_WIDTH, &w);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, mip, GL_TEXTURE_HEIGHT, &h);
				if(w != GLint(std::max(1u, widths[i] >> mip)) || h != GLint(std::max(1u, heights[i] >> mip))) break;
				last_mip = mip;
			}
			last_levels[i] = last_mip;
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, last_mip);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, last_mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		return last_levels;
	}
	void refresh_government() {
		const auto& sprite = data.catalog.government_sprite;
		if(!government_pixels.empty())
			controls.set_government_bitmap(government_pixels.data(), int(government_width), int(government_height), sprite.frames);
		else controls.refresh_government_icon(sprite);
	}
	GLuint load_world_normals(std::filesystem::path const& path, bool tiled = false) {
		const auto bytes = read_pdx_asset(path);
		if(bytes.empty()) return 0;
		int w = 0, h = 0, channels = 0;
		const auto size = int(bytes.size());
		auto const* encoded = reinterpret_cast<unsigned char const*>(bytes.data());
		GLint limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
		if(!stbi_info_from_memory(encoded, size, &w, &h, &channels) || w <= 0 || h <= 0 ||
				w > limit || h > limit || uint64_t(w) * h > 32'000'000) return 0;
		std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(stbi_load_from_memory(encoded, size, &w, &h, &channels, 3),
			stbi_image_free);
		if(!pixels) return 0;
		GLuint id = 0;
		glGenTextures(1, &id);
		glBindTexture(GL_TEXTURE_2D, id);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.get());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, tiled ? GL_REPEAT : GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		return id;
	}
	void load_ground_tiles(std::vector<unsigned char> const& indices, unsigned w, unsigned h) {
		uint32_t tw = 0, th = 0;
		ground_textures[2] = load_preview_dds(data.catalog.asset(L"map/terrain/atlas0.dds"), tw, th);
		if(!ground_textures[2] || tw < 4 || th < 4 || tw % 4 || th % 4) return;
		uint32_t nw = 0, nh = 0;
		ground_textures[3] = load_preview_dds(data.catalog.asset(L"map/terrain/atlas_normal0.dds"), nw, nh);
		if(ground_textures[3] && (nw != tw || nh != th)) {
			glDeleteTextures(1, &ground_textures[3]);
			ground_textures[3] = 0;
		}
		const auto last_tile_mip = [&](GLuint handle) {
			glBindTexture(GL_TEXTURE_2D, handle);
			GLint mip = 0;
			while(mip < 6) {
				GLint mw = 0, mh = 0;
				glGetTexLevelParameteriv(GL_TEXTURE_2D, mip + 1, GL_TEXTURE_WIDTH, &mw);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, mip + 1, GL_TEXTURE_HEIGHT, &mh);
				if(mw < 32 || mh < 32 || mw % 4 || mh % 4) break;
				++mip;
			}
			return mip;
		};
		terrain_max_mip = last_tile_mip(ground_textures[2]);
		if(ground_textures[3]) terrain_max_mip = std::min(terrain_max_mip, last_tile_mip(ground_textures[3]));
		for(GLuint atlas : {ground_textures[2], ground_textures[3]}) if(atlas) {
			glBindTexture(GL_TEXTURE_2D, atlas);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, terrain_max_mip);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, terrain_max_mip > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
		}
		glGenTextures(1, &ground_textures[1]);
		glBindTexture(GL_TEXTURE_2D, ground_textures[1]);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, GLsizei(w), GLsizei(h), 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, indices.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		ogl::set_gltex_parameters(ground_textures[1], GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
	}
	void initialize(std::vector<unsigned char> const* river_pixels = nullptr,
			std::vector<unsigned char> const* terrain_pixels = nullptr, std::filesystem::path const& height_path = {},
			preview_terrain_classes const& terrain_classes = {}) {
		ogl::create_opengl_context(state);
		if(!state.open_gl.context || !GLEW_VERSION_4_3)
			throw std::runtime_error("World preview requires OpenGL 4.3");
		while(glGetError() != GL_NO_ERROR) {}
		// Preview colors are already authored for presentation. Keep attachment conversion explicit.
		glDisable(GL_FRAMEBUFFER_SRGB);
		const std::string study_define = study_water ? "#define MERCATOR_WATER_STUDY\n" : "";
		program = ogl::create_program(study_define + preview_camera_glsl + relief_glsl + preview_relief_vertex,
			std::string(use_water_refraction ? "#define MERCATOR_WATER_REFRACTION\n" : "") + study_define +
			(refraction.source_shading ? "#define MERCATOR_SEA_COVERAGE\n#define MERCATOR_SOURCE_WAVE_NORMAL\n" : "") +
			(terrain_source_lod ? "#define MERCATOR_TERRAIN_SOURCE_LOD\n" : "") +
			preview_lighting_glsl + preview_terrain_glsl + preview_season_glsl + preview_contour_raster_glsl + preview_contours_glsl +
			preview_sea_opacity_glsl + preview_map_fragment);
		lighting.bind(program);
		configure_preview_season_samplers(program);
		glUniform1f(glGetUniformLocation(program, "snow_height_scale"), preview_height_code_scale);
		glUniform1uiv(glGetUniformLocation(program, "snow_indices[0]"), GLsizei(terrain_classes.snow.size()), terrain_classes.snow.data());
		glUniform1uiv(glGetUniformLocation(program, "water_indices[0]"), GLsizei(terrain_classes.water.size()), terrain_classes.water.data());
		auto& raster = state.map_state.map_data;
		glGenVertexArrays(map::display_data::vo_count, raster.vao_array);
		glGenBuffers(map::display_data::vo_count, raster.vbo_array);
		GLint texture_limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &texture_limit);
		if(texture_limit <= 0 || raster.size_x > unsigned(texture_limit) || raster.size_y > unsigned(texture_limit))
			throw std::runtime_error("Province raster exceeds the GPU texture limit");
		raster.create_meshes();
		if(!height_path.empty()) relief.load(read_pdx_asset(height_path), raster.size_x, raster.size_y, raster.land_vertex_count,
			raster.province_id_map, province::to_map_id(state.province_definitions.first_sea_province), true);
		glBindVertexArray(raster.vao_array[map::display_data::vo_land]);
		glGenBuffers(1, &elements);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, elements);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, raster.map_indices.size() * sizeof(uint16_t), raster.map_indices.data(), GL_STATIC_DRAW);
		raster.textures[0] = upload_preview_province_raster(raster.province_id_map, int(raster.size_x), int(raster.size_y));
		glGenTextures(1, &palette);
		glBindTexture(GL_TEXTURE_2D, palette);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
		ogl::set_gltex_parameters(palette, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		raster.gen_prov_color_texture(palette, data.synthetic ? data.colors : data.catalog.political_colors);
		{
			std::vector<std::array<uint16_t, 2>> lookup(256 * 256);
			for(size_t i = 0; i < data.catalog.owners.size(); ++i) {
				lookup[i][0] = uint16_t(data.catalog.owners[i]);
				if(i < data.catalog.lakes.size()) lookup[i][1] = data.catalog.lakes[i];
			}
			glGenTextures(1, &border_owners);
			glBindTexture(GL_TEXTURE_2D, border_owners);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, 256, 256, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, lookup.data());
			ogl::set_gltex_parameters(border_owners, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		}
		if(use_river_material && river_pixels) {
			using material = preview_river_material;
			auto& textures = boundaries.river_material.textures;
			textures[material::bottom] = load_map_dds(L"Riverbottom_Diffuse.dds");
			textures[material::surface] = load_map_dds(L"RiverSurface_diffuse.dds");
			textures[material::bottom_normal] = load_world_normals(data.catalog.asset(L"map/terrain/River_normal.bmp"));
			textures[material::surface_normal] = load_map_dds(L"RiverSurface_normal.dds");
			for(unsigned i = 0; i < textures.size(); ++i) if(textures[i]) {
				glBindTexture(GL_TEXTURE_2D, textures[i]);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, i == material::surface_normal ? GL_REPEAT : GL_CLAMP_TO_EDGE);
			}
		}
		boundaries.province_areas = data.catalog.areas;
		boundaries.ribbon_half = .5f * float(data.catalog.defines.get("NGraphics.BORDER_WIDTH", 1.5));
		boundaries.initialize(raster.province_id_map, raster.size_x, raster.size_y, data.catalog.owners, data.catalog.lakes,
			province::to_map_id(state.province_definitions.first_sea_province), river_pixels, lighting,
			use_height_coast && relief.heights.size() == size_t(raster.size_x) * raster.size_y ? &relief.heights : nullptr, height_coast_level);
		if(!data.synthetic) {
			marker_program = ogl::create_program(marker_vertex, marker_fragment);
			glGenVertexArrays(1, &marker_vao);
			glGenBuffers(1, &marker_vbo);
			glBindVertexArray(marker_vao);
			glBindBuffer(GL_ARRAY_BUFFER, marker_vbo);
			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
			glEnableVertexAttribArray(0);
			glVertexAttribDivisor(0, 1);
			marker_points.reserve(data.catalog.countries.size() + data.catalog.sites.size());
			captions_loaded = labels.initialize(data.catalog, [&](auto const& path, auto& font_width, auto& font_height) {
				return load_preview_dds(path, font_width, font_height);
			});
			models.initialize(data.catalog.models.size(), lighting);
			if(data.catalog.flag_model != UINT_MAX) build_flag_atlas();
			models.set_unit_colors(data.catalog.countries);
			ground_textures[0] = load_world_normals(data.catalog.asset(L"map/world_normal.bmp"));
			if(!refraction.source_shading || study_water)
				wave_normal = load_world_normals(data.catalog.asset(L"map/terrain/waternormal.bmp"), true);
			tree_tint = load_world_normals(data.catalog.asset(L"map/terrain/Tree_tint.bmp"), true);
			if(data.catalog.foliage_calendar.loaded)
				tree_season = load_world_normals(data.catalog.asset(L"map/terrain/Tree_season.bmp"), true);
			// EU4's WaterNoise is fractal_noise.tga (FUN_141301b40 loader slot 0xc, bound at sampler 4 by FUN_1412e6fc0);
			// noise-2d.dds is never opened by eu4.exe.
			wave_noise = load_world_normals(data.catalog.asset(L"map/terrain/fractal_noise.tga"), true);
			uint32_t cube_width = 0, cube_height = 0;
			reflection = load_preview_dds(data.catalog.asset(L"map/terrain/reflection.dds"), cube_width, cube_height,
				ogl::SOIL_FLAG_DDS_CUBEMAP);
			if(reflection) {
				// The vanilla Direct3D 9 sampler filters within a cubemap face.
				if(seamless_water_reflections) glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
				else glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
				glGetTexParameteriv(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, &reflection_last_mip);
			}
			if(wave_noise) {
				glBindTexture(GL_TEXTURE_2D, wave_noise);
				GLint mip_width = 0;
				glGetTexLevelParameteriv(GL_TEXTURE_2D, 1, GL_TEXTURE_WIDTH, &mip_width);
				// A one-level normal source has no loaded levels to filter. Auto-generated
				// mips averaged away the installed wave variation at ordinary zoom.
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip_width > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
			}
			if(terrain_pixels) load_ground_tiles(*terrain_pixels, raster.size_x, raster.size_y);
			read_small_dds(data.catalog.development_sprite, development_pixels, development_width, development_height);
			controls.refresh_development_icon(development_pixels, development_width, development_height);
			if(data.catalog.government_sprite.path.extension() == L".dds")
				read_small_dds(data.catalog.government_sprite.path, government_pixels, government_width, government_height);
			refresh_government();
			map_layers[0] = load_map_dds(L"colormap_summer.dds");
			map_layers[1] = load_map_dds(L"colormap_water.dds");
			// The underwater pass's TerrainDiffuse (loader slot 0x33, bound by FUN_1412e6890), tiled MAP_SIZE / 32 times.
			if((underwater_tile = load_map_dds(L"underwater_terrain.dds"))) {
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
			}
			if(use_water_refraction) {
				refraction.tile = load_map_dds(L"underwater_terrain.dds");
				if(refraction.tile) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
			}
			load_seasonal_materials(terrain_pixels);
			load_border_material();
			boundaries.ribbon_available = border_material[0] && border_material[1];
			upload_border_controllers();
			boundaries.set_eu4_borders(eu4_border_materials, .5f * float(data.catalog.defines.get("NGraphics.BORDER_WIDTH", 1.5)));
			load_trade_routes(raster.size_x, raster.size_y);
			if((occupation_mask = load_map_dds(L"occupation.dds"))) {
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
				glGenTextures(1, &occupation_palette);
				glBindTexture(GL_TEXTURE_2D, occupation_palette);
				glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
				ogl::set_gltex_parameters(occupation_palette, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
				raster.gen_prov_color_texture(occupation_palette, data.catalog.occupation_colors);
			}
		}
		if(glGetError() != GL_NO_ERROR) throw std::runtime_error("Preview mesh or texture upload failed");
	}
	void clear_hidden_selection() {
		if(!selected || !visibility.concealed(selected)) return;
		selected = 0;
		state.map_state.set_selected_province(province::from_map_id(0));
		update_label();
	}
	void set_visibility(unsigned observer, std::span<const preview_visibility> provinces, preview_clock::duration fade = {}) {
		if(provinces.empty()) {
			if(visibility.active()) labels.invalidate_layout();
			visibility.clear();
			return;
		}
		if(!observer || provinces.size() != data.colors.size() || provinces.size() > 65536)
			throw std::invalid_argument("Visibility needs an observer and a complete compact province palette");
		const bool was_active = visibility.active();
		if(!visibility.update(observer, provinces, fade)) return;
		if(was_active || visibility.active()) labels.invalidate_layout();
		clear_hidden_selection();
		if(!visibility.active()) return;
		if(!visibility_program) {
			load_surface_noise();
			visibility_program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + preview_relief_vertex,
				preview_visibility_fragment);
			glGenTextures(1, &visibility_texture);
			glBindTexture(GL_TEXTURE_2D, visibility_texture);
			glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
			ogl::set_gltex_parameters(visibility_texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
			glGenTextures(1, &visibility_scene);
			glBindTexture(GL_TEXTURE_2D, visibility_scene);
			ogl::set_gltex_parameters(visibility_scene, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		}
		const auto source = visibility.pixels();
		const auto rows = GLsizei(provinces.size() / 256), tail = GLsizei(provinces.size() % 256);
		glBindTexture(GL_TEXTURE_2D, visibility_texture);
		if(rows) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, rows, GL_RGBA, GL_UNSIGNED_BYTE, source.data());
		if(tail) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, rows, tail, 1, GL_RGBA, GL_UNSIGNED_BYTE, source.data() + size_t(rows) * 1024);
	}
	void draw_map_mesh(GLuint mesh_program, preview_camera const& pose, std::array<glm::vec2, 2> const& limits) {
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		const auto center_loc = glGetUniformLocation(mesh_program, "map_center");
		const auto eye = pose.eye();
		glUniform2fv(glGetUniformLocation(mesh_program, "map_size"), 1, &pose.size.x);
		glUniformMatrix4fv(glGetUniformLocation(mesh_program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
		glUniform3fv(glGetUniformLocation(mesh_program, "camera_eye"), 1, &eye.x);
		glUniform1i(glGetUniformLocation(mesh_program, "camera_perspective"), pose.perspective);
		glBindVertexArray(raster.vao_array[map::display_data::vo_land]);
		glEnable(GL_PRIMITIVE_RESTART);
		glPrimitiveRestartIndex(UINT16_MAX);
		for(int copy = -1; copy <= 1; ++copy) {
			const auto center = (camera.pos + glm::vec2(float(copy), 0.f)) * pose.size;
			if(center.x + limits[1].x < 0.f || center.x + limits[0].x > pose.size.x) continue;
			glUniform2fv(center_loc, 1, &center.x);
			glDrawElements(GL_TRIANGLE_STRIP, GLsizei(raster.map_indices.size() - 1), GL_UNSIGNED_SHORT, nullptr);
			++draw_calls;
		}
		glDisable(GL_PRIMITIVE_RESTART);
	}
	void prepare_surface_probes(std::string_view height_source, std::span<const uint8_t> rivers,
			preview_terrain_classes const& classes) {
		if(surface_program) return;
		const auto& raster = state.map_state.map_data;
		const auto upload = [&](GLuint& texture, std::span<const uint8_t> cells) {
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, GLsizei(raster.size_x), GLsizei(raster.size_y), 0, GL_RED_INTEGER,
				GL_UNSIGNED_BYTE, cells.data());
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		};
		if(!height_source.empty()) {
			const auto source = preview_height_bitmap::decode(height_source, raster.size_x, raster.size_y);
			if(!source) throw std::runtime_error("Unsupported heightmap for surface probes");
			std::vector<uint8_t> heights(raster.province_id_map.size());
			for(unsigned y = 0; y < raster.size_y; ++y)
				for(unsigned x = 0; x < raster.size_x; ++x)
					heights[size_t(y) * raster.size_x + x] = uint8_t(source->at(x, y));
			upload(surface_inputs[0], heights);
		}
		if(!rivers.empty()) {
			if(rivers.size() != raster.province_id_map.size()) throw std::runtime_error("Invalid river raster dimensions for surface probes");
			upload(surface_inputs[1], rivers);
		}
		surface_program = ogl::create_program(std::string("#version 400\n") + preview_camera_glsl + relief_glsl + preview_relief_vertex,
			std::string("#version 400\n#define MERCATOR_SURFACE_PROBE\n") +
			(terrain_source_lod ? "#define MERCATOR_TERRAIN_SOURCE_LOD\n" : "") +
			(refraction.source_shading ? "#define MERCATOR_SOURCE_WAVE_NORMAL\n" : "") + preview_lighting_glsl + preview_terrain_glsl + preview_season_glsl +
			preview_contour_raster_glsl + preview_contours_glsl + preview_sea_opacity_glsl + preview_map_fragment + preview_surface_probe_main);
		if(!surface_program) throw std::runtime_error("Cannot compile the map surface probe shader");
		lighting.bind(surface_program);
		configure_preview_season_samplers(surface_program);
		glUniform1uiv(glGetUniformLocation(surface_program, "snow_indices[0]"), GLsizei(classes.snow.size()), classes.snow.data());
		glUniform1uiv(glGetUniformLocation(surface_program, "water_indices[0]"), GLsizei(classes.water.size()), classes.water.data());
	}

	static void report_surface_bindings(GLuint shader, std::ostream& out) {
		constexpr std::array samplers{"province_raster", "political_palette", "terrain_color", "water_color",
			"occupation_mask", "occupation_palette", "height_grid", "world_normal", "terrain_index", "diffuse_tiles",
			"normal_tiles", "bathymetry", "waves", "wave_noise", "border_owners", "water_reflections", "border_diffuse", "border_tint_mask",
			"season_color_second", "winter_field", "snow_noise", "refraction_scene", "sea_height"};
		GLint active = 0;
		glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
		out << "sampler\tunit\ttarget\ttexture\twidth\theight\tinternal_format\n";
		for(auto name : samplers) {
			const auto location = glGetUniformLocation(shader, name);
			if(location < 0) continue;
			const std::string_view sampler(name);
			const bool cube = sampler == "water_reflections";
			const GLenum binding = cube ? GL_TEXTURE_BINDING_CUBE_MAP : GL_TEXTURE_BINDING_2D;
			const GLenum target = cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X : GL_TEXTURE_2D;
			GLint unit = 0, texture = 0, w = 0, h = 0, format = 0;
			glGetUniformiv(shader, location, &unit);
			glActiveTexture(GL_TEXTURE0 + GLenum(unit));
			glGetIntegerv(binding, &texture);
			if(texture) {
				glGetTexLevelParameteriv(target, 0, GL_TEXTURE_WIDTH, &w);
				glGetTexLevelParameteriv(target, 0, GL_TEXTURE_HEIGHT, &h);
				glGetTexLevelParameteriv(target, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
			}
			out << name << '\t' << unit << '\t' << (cube ? "cube" : "2D") << '\t'
				<< texture << '\t' << w << '\t' << h << '\t' << format << '\n';
		}
		glActiveTexture(GLenum(active));
	}

	bool prepare_water_refraction(preview_camera const& pose, float displacement, unsigned first_water) {
		if(!use_water_refraction || !refraction.tile || !first_water) return false;
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		const preview_refraction_key key{camera.pos, {width, height}, camera.zoom, displacement,
			pose.perspective, light_terrain && ground_textures[0],
			refraction.source_shading && water_study_operation == preview_water_study_bed_tint};
		if(refraction.cached && *refraction.cached == key) return true;
		if(!refraction.program) {
			refraction.program = ogl::create_program(std::string(preview_camera_glsl) + preview_seabed_vertex,
				std::string(refraction.source_shading ? "#define MERCATOR_UNDERWATER_LIGHT\n" : "") +
				preview_lighting_glsl + preview_seabed_fragment);
			if(!refraction.program) return false;
		}
		GLint previous = 0;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
		glActiveTexture(GL_TEXTURE0 + preview_refraction_unit);
		refraction.bind_target(key.viewport);
		constexpr std::array clear_color{0.f, 0.f, 0.f, 0.f};
		glClearBufferfv(GL_COLOR, 0, clear_color.data());
		if(pose.perspective) {
			glEnable(GL_DEPTH_TEST);
			glDepthFunc(GL_LESS);
			glClear(GL_DEPTH_BUFFER_BIT);
		} else glDisable(GL_DEPTH_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_CULL_FACE);
		lighting.bind(refraction.program);
		const auto bind = [&](char const* name, GLint unit, GLuint texture) {
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(GL_TEXTURE_2D, texture);
			glUniform1i(glGetUniformLocation(refraction.program, name), unit);
		};
		bind("province_raster", 0, raster.textures[0]);
		bind("bathymetry", 10, relief.depth_texture());
		bind("world_normal", preview_world_normal_unit, ground_textures[0]);
		bind("terrain_color", 2, map_layers[0]);
		bind("water_color", 3, map_layers[1]);
		bind("seabed_tile", preview_seabed_tile_unit, refraction.tile);
		if(refraction.source_shading) {
			bind("border_owners", preview_border_texture_unit, border_owners);
			glUniform1i(glGetUniformLocation(refraction.program, "use_water_tint"), key.water_tint);
		}
		glUniform1i(glGetUniformLocation(refraction.program, "first_water"), GLint(first_water));
		glUniform1i(glGetUniformLocation(refraction.program, "light_seabed"), key.lit);
		const float datum = float(relief.coast_height());
		const float depth_scale = displacement * preview_height_code_scale;
		glUniform1f(glGetUniformLocation(refraction.program, "depth_scale"), depth_scale);
		glUniform1f(glGetUniformLocation(refraction.program, "coast_height"), datum);
		draw_map_mesh(refraction.program, pose, pose.visible_bounds(-depth_scale * datum));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(previous));
		refraction.cached = key;
		++refraction.passes;
		return true;
	}

	void draw(std::ostream* sampler_report = nullptr, preview_surface_probe probe = preview_surface_probe::none) {
		advance_army_walk();
		// Sections of the frame for MERCATOR_FRAME_PROFILE: each ends with glFinish while profiling, so GPU work counts
		// where it was issued.
		std::optional<preview_clock_profile> section;
		const auto begin_section = [&](char const* name) {
			if(!preview_clock_profile::on) return;
			glFinish();
			section.reset();
			section.emplace(name);
		};
		begin_section("draw: refresh maps");
		refresh_peace_map(); // the peace map mode follows the peace window's target and selection
		refresh_relations_map(); // the diplomacy map mode follows the selected country and the day
		refresh_player_fog(); // EU4's fog of war follows the player and the day
		begin_section("draw: terrain and map");
		const bool probing = probe != preview_surface_probe::none;
		const auto active_program = probing ? surface_program : program;
		draw_calls = 0;
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		const auto pose = camera_pose();
		const auto displacement = terrain_amount();
		const auto limits = pose.visible_bounds(displacement * relief.peak());
		const bool has_visibility = visibility.active();
		const auto first_water = province::to_map_id(state.province_definitions.first_sea_province);
		const bool water_surface = !flat_mode() && animate_water && (refraction.source_shading || wave_normal) &&
			wave_noise && relief.depth_texture() && terrain_available();
		const bool use_refraction = water_surface && (!probing || probe == preview_surface_probe::water_refraction) &&
			prepare_water_refraction(pose, displacement, first_water);
		glViewport(0, dock(), width, height);
		glClearColor(0.055f, 0.075f, 0.105f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT | (pose.perspective ? GL_DEPTH_BUFFER_BIT : 0));
		if(pose.perspective) {
			glEnable(GL_DEPTH_TEST);
			glDepthFunc(GL_LESS);
		} else glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(active_program);
		glUniform1f(glGetUniformLocation(active_program, "zoom"), camera.zoom);
		glUniform1i(glGetUniformLocation(active_program, "height_grid"), 5);
		glUniform1i(glGetUniformLocation(active_program, "height_sections"), GLint(relief.subdivisions()));
		glUniform1f(glGetUniformLocation(active_program, "relief_amount"), displacement);
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, relief.handle());
		glUniform1i(glGetUniformLocation(active_program, "world_light"), lit_mode() && light_terrain && ground_textures[0]);
		glUniform1i(glGetUniformLocation(active_program, "political_surface"),
			lit_mode() && light_terrain && map_layers[0] && terrain_mix < 1.f);
		glUniform1i(glGetUniformLocation(active_program, "terrain_tiles_enabled"), detail_terrain && ground_textures[1]);
		glUniform1i(glGetUniformLocation(active_program, "terrain_normals_enabled"), light_terrain && ground_textures[3]);
		glUniform1i(glGetUniformLocation(active_program, "terrain_max_mip"), terrain_max_mip);
		constexpr std::array ground_names{"world_normal", "terrain_index", "diffuse_tiles", "normal_tiles"};
		for(unsigned i = 0; i < ground_textures.size(); ++i) {
			glActiveTexture(GL_TEXTURE0 + preview_world_normal_unit + i);
			glBindTexture(GL_TEXTURE_2D, ground_textures[i]);
			glUniform1i(glGetUniformLocation(active_program, ground_names[i]), GLint(preview_world_normal_unit + i));
		}
		glUniform1i(glGetUniformLocation(active_program, "selected"), selected);
		glUniform1i(glGetUniformLocation(active_program, "selected_country"), GLint(country));
		glUniform1f(glGetUniformLocation(active_program, "terrain_mix"), terrain_mix);
		const float pixels_per_texel = pose.pixels_per_texel;
		const float contour_mix = std::clamp((pixels_per_texel - 4.f) / 4.f, 0.f, 1.f);
		const float contour_offset = smooth_contours ? glm::smoothstep(1.f, 2.5f, pixels_per_texel) : 0.f;
		glUniform1f(glGetUniformLocation(active_program, "contour_offset_strength"), contour_offset);
		glUniform1i(glGetUniformLocation(active_program, "refine_border_junctions"), refine_border_junctions);
		auto stroke = border_style(camera.zoom, terrain_mix, pixels_per_texel, overview_sea_borders && !flat_mode(),
			restore_mode != preview_restore_mode::off && !flat_mode());
		if(frontend.in_main_menu()) {
			// EU4's main menu shows no sea-zone or country lines, only the faint province lines (fe_mainmenu.png, measured).
			stroke.ink[sea_border].a = 0.f;
			stroke.ink[country_border] = stroke.ink[province_border];
			stroke.radius[country_border] = stroke.radius[province_border];
		}
		glUniform1f(glGetUniformLocation(active_program, "texels_per_pixel"), 1.f / pixels_per_texel);
		glUniform1f(glGetUniformLocation(active_program, "contour_mix"), contour_mix);
		glUniform1i(glGetUniformLocation(active_program, "contour_strokes"), outlines);
		// The shore line is drawn by the tiled vector path at every zoom, offset onto the water as EU4 draws it; the
		// fragment contour no longer strokes shores.
		const bool fragment_owns_shore = false;
		const float shore_strength = align_shore_strokes ? float(fragment_owns_shore) : contour_mix;
		glUniform1f(glGetUniformLocation(active_program, "shore_contour_strength"), fragment_shore_strokes && align_shore_strokes ? shore_strength : 0.f);
		// EU4's sea coast follows the heightmap: land below the water plane (height code 95) shows the sea, and the
		// coast line runs 0.17 texels outside that contour (registered against a live EU4 view of Denmark). The
		// tiled vector coast line carries it at overview scales, where the heightmap is finer than a pixel.
		{
			constexpr GLint coast_heightmap_unit = 34;
			glActiveTexture(GL_TEXTURE0 + coast_heightmap_unit);
			glBindTexture(GL_TEXTURE_2D, relief.sea_height_texture());
			glUniform1i(glGetUniformLocation(active_program, "coast_heightmap"), coast_heightmap_unit);
			// Off: compared with the live view, EU4's coast keeps the province map's shapes (Samso's eastern prong),
			// which the heightmap contour rounds away. EU4's gap between land and outline is a colour inset instead.
			glUniform1i(glGetUniformLocation(active_program, "height_coast"), use_height_coast && relief.sea_height_texture() != 0);
			glUniform1f(glGetUniformLocation(active_program, "shore_inset"), shore_inset);
			glUniform1f(glGetUniformLocation(active_program, "shore_inset_width"), shore_inset_width);
			glUniform1f(glGetUniformLocation(active_program, "height_coast_level"), height_coast_level);
			glUniform1f(glGetUniformLocation(active_program, "height_coast_offset"), height_coast_offset);
			glUniform1f(glGetUniformLocation(active_program, "height_coast_spread"), height_coast_spread);
			// The coast outline is the traced vector line; the fragment line stays off.
			glUniform1f(glGetUniformLocation(active_program, "height_coast_strength"), 0.f);
		}
		// EU4's border0 and border1 strips (preview_boundaries eu4_strips) are the sea-zone, province and shore lines; the
		// fitted contour would double them.
		if(boundaries.eu4_strips_drawn(preview_boundaries::sea_strips)) stroke.ink[sea_border].a = 0.f;
		if(boundaries.eu4_strips_drawn(preview_boundaries::plain_strips))
			for(const auto kind : {province_border, coast_border, lake_border}) stroke.ink[kind].a = 0.f;
		glUniform1fv(glGetUniformLocation(active_program, "border_radius[0]"), GLsizei(stroke.radius.size()), stroke.radius.data());
		glUniform4fv(glGetUniformLocation(active_program, "border_ink[0]"), GLsizei(stroke.ink.size()), &stroke.ink.front().x);
		glActiveTexture(GL_TEXTURE0 + preview_border_texture_unit);
		glBindTexture(GL_TEXTURE_2D, border_owners);
		glUniform1i(glGetUniformLocation(active_program, "border_owners"), preview_border_texture_unit);
		glActiveTexture(GL_TEXTURE16);
		glBindTexture(GL_TEXTURE_2D, border_material[0]);
		glUniform1i(glGetUniformLocation(active_program, "border_diffuse"), 16);
		glActiveTexture(GL_TEXTURE17);
		glBindTexture(GL_TEXTURE_2D, border_material[1]);
		glUniform1i(glGetUniformLocation(active_program, "border_tint_mask"), 17);
		glUniform1i(glGetUniformLocation(active_program, "border_material_enabled"), border_material[0] != 0);
		glUniform1i(glGetUniformLocation(active_program, "border_mip_filtering"), border_mip_filtering);
		const auto water_color = flat_mode() ? water_style{}.color : water.color;
		glUniform3fv(glGetUniformLocation(active_program, "water_tint"), 1, &water_color.x);
		const float material_weight = water_surface
			? (use_refraction ? 1.f : glm::mix(.89f, 1.f, terrain_mix)) : terrain_mix;
		const float legacy_water_weight = material_weight * water.shade.value_or(.72f);
		// Keep the overview blend. At close range the palette otherwise mutes moving surface detail.
		const float local_detail = water_surface && !water.shade ? glm::smoothstep(8.f, 26.f, camera.zoom) : 0.f;
		glUniform1f(glGetUniformLocation(active_program, "water_weight"), glm::mix(legacy_water_weight, 1.f, local_detail));
		if(study_water && !probing)
			glUniform1f(glGetUniformLocation(active_program, "study_legacy_water_weight"), legacy_water_weight);
		glUniform1i(glGetUniformLocation(active_program, "first_water"), first_water);
		glActiveTexture(GL_TEXTURE10);
		glBindTexture(GL_TEXTURE_2D, relief.depth_texture());
		glUniform1i(glGetUniformLocation(active_program, "bathymetry"), 10);
		glActiveTexture(GL_TEXTURE11);
		glBindTexture(GL_TEXTURE_2D, wave_normal);
		glUniform1i(glGetUniformLocation(active_program, "waves"), 11);
		glActiveTexture(GL_TEXTURE12);
		glBindTexture(GL_TEXTURE_2D, wave_noise);
		glUniform1i(glGetUniformLocation(active_program, "wave_noise"), 12);
		glActiveTexture(GL_TEXTURE14);
		glBindTexture(GL_TEXTURE_CUBE_MAP, reflection);
		if(reflection && water.reflection_mip_limit) {
			const float limit = close_reflection_mip_limit(camera.zoom);
			if(bound_reflection_mip_limit != limit) {
				glTexParameterf(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LOD, limit);
				bound_reflection_mip_limit = limit;
			}
		}
		glUniform1i(glGetUniformLocation(active_program, "water_reflections"), 14);
		glUniform1i(glGetUniformLocation(active_program, "reflect_water"), reflection != 0);
		glUniform1i(glGetUniformLocation(active_program, "water_surface"), water_surface);
		// The installed map's sea is drawn with EU4's own water shader (eu4_water_surface in the map shader).
		constexpr GLint underwater_tile_unit = 29;
		glActiveTexture(GL_TEXTURE0 + underwater_tile_unit);
		glBindTexture(GL_TEXTURE_2D, underwater_tile);
		glUniform1i(glGetUniformLocation(active_program, "underwater_tile"), underwater_tile_unit);
		// Mercator's earlier water experiments (MERCATOR_WATER_REFRACTION, the water study, a fixed water shade) keep their
		// own fitted material so they can still be compared.
		const bool eu4_water = water_surface && !data.synthetic && underwater_tile != 0 && !use_water_refraction && !study_water &&
			!water.shade;
		glUniform1i(glGetUniformLocation(active_program, "eu4_water"), eu4_water);
		glUniform2f(glGetUniformLocation(active_program, "viewport_pixels"), float(width), float(height));
		glUniform3fv(glGetUniformLocation(active_program, "water_fog_color"), 1, &lighting.distance_fog_color.x);
		glUniform3fv(glGetUniformLocation(active_program, "water_fog_range"), 1, &lighting.distance_fog_range.x);
		if(probing || refraction.tile) {
			glUniform1i(glGetUniformLocation(active_program, "refract_water"), use_refraction);
			glUniform1i(glGetUniformLocation(active_program, "refraction_scene"), preview_refraction_unit);
			glUniform2f(glGetUniformLocation(active_program, "inv_water_viewport"), 1.f / float(width), 1.f / float(height));
			glUniform1f(glGetUniformLocation(active_program, "water_viewport_bottom"), float(dock()));
			glActiveTexture(GL_TEXTURE0 + preview_refraction_unit);
			glBindTexture(GL_TEXTURE_2D, use_refraction ? refraction.color : 0);
		}
		if(probing || refraction.source_shading) {
			constexpr GLint sea_height_unit = 32;
			glActiveTexture(GL_TEXTURE0 + sea_height_unit);
			glBindTexture(GL_TEXTURE_2D, relief.sea_height_texture());
			glUniform1i(glGetUniformLocation(active_program, "sea_height"), sea_height_unit);
			glUniform1i(glGetUniformLocation(active_program, "sea_coverage_available"), relief.sea_height_texture() != 0);
			const bool source_specular = refraction.source_shading &&
				(probing ? use_water_refraction && refraction.tile && water_surface : use_refraction);
			glUniform1i(glGetUniformLocation(active_program, "use_source_water_specular"), source_specular);
			if(!probing)
				glUniform1i(glGetUniformLocation(active_program, "use_sea_coverage"), use_refraction && !water.shade);
		}
		glUniform1f(glGetUniformLocation(active_program, "coast_height"), float(relief.coast_height()));
		glUniform1f(glGetUniformLocation(active_program, "wave_time"), wave_time);
		glUniform1f(glGetUniformLocation(active_program, "wave_clock_rate"), water_clock_rate);
		if(study_water && !probing) {
			glUniform1i(glGetUniformLocation(active_program, "water_study"), water_study_operation);
			glUniform1f(glGetUniformLocation(active_program, "study_overhead_eye"),
				study_overhead_eye ? pose.overhead_eye_height(camera.zoom) : 0.f);
			glUniform3fv(glGetUniformLocation(active_program, "study_fog_color"), 1, &lighting.distance_fog_color.x);
			glUniform3fv(glGetUniformLocation(active_program, "study_fog_range"), 1, &lighting.distance_fog_range.x);
		}
		const auto date = state.current_date.to_ymd(state.start_date);
		const auto& seasons = data.catalog.seasons;
		const bool seasonal = show_seasons && !flat_mode() && seasons.loaded;
		const auto season = seasonal ? seasons.sample(date) : preview_season_sample{};
		const float equator = 1.f - lighting.season_equator_y / float(state.map_state.map_data.size_y);
		const bool restore_scene = !probing && !flat_mode() && restore_mode != preview_restore_mode::off;
		const bool restore_profiles = restore_scene && restore_mode == preview_restore_mode::seasonal;
		const bool scene_profiles = seasonal && show_season_light && equator > 0.f && equator < 1.f;
		const bool seasonal_light = scene_profiles && light_terrain && !restore_profiles;
		glUniform1f(glGetUniformLocation(active_program, "season_equator"), seasonal_light ? equator : 0.f);
		if(seasonal_light) {
			constexpr std::array<char const*, 3> uniforms{"season_light[0]", "season_light[1]", "season_light[2]"};
			for(unsigned band = 0; band < uniforms.size(); ++band) {
				const auto color = glm::mix(seasons.balance[unsigned(season.first)][band],
					seasons.balance[unsigned(season.second)][band], season.mix);
				glUniform3f(glGetUniformLocation(active_program, uniforms[band]), color.r, color.g, color.b);
			}
		}
		const auto layer = [&](preview_season kind) {
			const auto texture = seasonal_palettes[unsigned(kind)];
			return texture ? texture : map_layers[0];
		};
		drawn_terrain_palette = layer(season.first);
		const auto second = layer(season.second);
		const auto seasonal_mix = drawn_terrain_palette != second ? season.mix : 0.f;
		const auto winter_amount = show_snow && winter_field ? season.snow : 0.f;
		glUniform1f(glGetUniformLocation(active_program, "season_mix"), seasonal_mix);
		glUniform1f(glGetUniformLocation(active_program, "winter_snow"), winter_amount);
		glUniform1i(glGetUniformLocation(active_program, "snow_field"), show_snow && winter_field != 0);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, drawn_terrain_palette);
		glUniform1i(glGetUniformLocation(active_program, "terrain_color"), 2);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, map_layers[1]);
		glUniform1i(glGetUniformLocation(active_program, "water_color"), 3);
		glActiveTexture(GL_TEXTURE0 + preview_second_season_unit);
		glBindTexture(GL_TEXTURE_2D, second);
		glActiveTexture(GL_TEXTURE0 + preview_winter_unit);
		glBindTexture(GL_TEXTURE_2D, winter_field);
		glActiveTexture(GL_TEXTURE0 + preview_snow_noise_unit);
		glBindTexture(GL_TEXTURE_2D, snow_noise);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, raster.textures[0]);
		glUniform1i(glGetUniformLocation(active_program, "province_raster"), 0);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, palette);
		glUniform1i(glGetUniformLocation(active_program, "political_palette"), 1);
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, occupation_mask);
		glUniform1i(glGetUniformLocation(active_program, "occupation_mask"), 4);
		glActiveTexture(GL_TEXTURE15);
		glBindTexture(GL_TEXTURE_2D, occupation_palette);
		glUniform1i(glGetUniformLocation(active_program, "occupation_palette"), 15);
		glUniform1i(glGetUniformLocation(active_program, "show_occupation"), occupation_mask && occupation_palette);
		if(probing) {
			glUniform1i(glGetUniformLocation(active_program, "surface_probe"), GLint(probe));
			glUniform1i(glGetUniformLocation(active_program, "probe_has_terrain"), ground_textures[1] != 0);
			glUniform1i(glGetUniformLocation(active_program, "probe_has_height"), surface_inputs[0] != 0);
			glUniform1i(glGetUniformLocation(active_program, "probe_has_river"), surface_inputs[1] != 0);
			glUniform1i(glGetUniformLocation(active_program, "probe_has_depth"), relief.depth_texture() != 0);
			glUniform1i(glGetUniformLocation(active_program, "probe_has_water_color"), map_layers[1] != 0);
			for(size_t i = 0; i < surface_inputs.size(); ++i) {
				glActiveTexture(GL_TEXTURE28 + GLenum(i));
				glBindTexture(GL_TEXTURE_2D, surface_inputs[i]);
			}
			glUniform1i(glGetUniformLocation(active_program, "probe_height"), 28);
			glUniform1i(glGetUniformLocation(active_program, "probe_river"), 29);
			draw_map_mesh(active_program, pose, limits);
			glDisable(GL_DEPTH_TEST);
			return;
		}
		if(sampler_report) report_surface_bindings(active_program, *sampler_report);
		const bool has_overlays = outlines || show_rivers;
		const bool level_plane = displacement == 0.f && pose.sine == 0.f;
		const float map_y = camera.pos.y * pose.size.y;
		// The visibility bounds already include the terrain height range and a stroke margin.
		const bool polar_edge_visible = map_y + limits[0].y <= 0.f || map_y + limits[1].y >= pose.size.y;
		bool clip_with_stencil = false;
		if(clip_map_edges && has_overlays && !level_plane && polar_edge_visible) {
			GLint framebuffer = 0, stencil = GL_NONE;
			glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
			glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, framebuffer ? GL_STENCIL_ATTACHMENT : GL_STENCIL,
				GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &stencil);
			clip_with_stencil = stencil != GL_NONE;
		}
		if(clip_with_stencil) {
			glEnable(GL_STENCIL_TEST);
			glStencilMask(1);
			glClearStencil(0);
			glClear(GL_STENCIL_BUFFER_BIT);
			glStencilFunc(GL_ALWAYS, 1, 1);
			glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
		}
		draw_map_mesh(active_program, pose, limits);
		if(clip_with_stencil) {
			glStencilMask(0);
			glStencilFunc(GL_EQUAL, 1, 1);
			glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
		}
		if(has_overlays) {
			glm::vec2 vertical_clip{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::max()};
			if(clip_map_edges && level_plane) {
				// OpenGL viewport Y goes up. Only the longitude repeats across map copies.
				const float center_y = dock() + .5f * pose.viewport.y;
				const float map_height_pixels = pose.size.y * pose.pixels_per_texel;
				vertical_clip = center_y + (camera.pos.y - glm::vec2(1.f, 0.f)) * map_height_pixels;
			}
			const auto& vector_stroke = stroke;
			boundaries.province_lines_only = frontend.in_main_menu();
			boundaries.sea_height_texture = relief.sea_height_texture();
			draw_calls += boundaries.draw(pose, limits, camera.pos, camera.zoom, terrain_mix,
				displacement, relief.subdivisions(), outlines, !flat_mode() && show_rivers, light_terrain && ground_textures[0],
				drawn_terrain_palette, second, seasonal_mix, animate_water ? wave_time : 0.f, vector_stroke,
				1.f - contour_mix, contour_offset, vector_shore_strokes && (!align_shore_strokes || !fragment_owns_shore),
				selected, country, vertical_clip, wave_time);
			// Every map mode draws the routes: trade mode with the scrolling arrows, the others with the dashed line.
			// FUN_1410a59a0 fades the routes out above DRAW_TRADEROUTES_CUTOFF (the trade mode's own cutoff in trade mode).
			const bool trade_mode = map_mode == preview_map_mode::trade;
			if(const auto eye = eu4_camera_height(); !eye || *eye < (trade_mode ? camera_settings.trade_routes_cutoff : camera_settings.routes_cutoff))
				draw_calls += trade_routes.draw(pose, camera.pos, displacement, relief.subdivisions(), vertical_clip, wave_time,
					trade_mode);
			// The selected armies' and fleets' orders: an arrow from where each stands along its path (EU4's moveArrow, or
			// retreatArrow while retreating).
			if(move_arrows.program && frontend.active) {
				std::array<std::vector<preview_move_arrows::vertex>, 2> arrows;
				auto const& cat = data.catalog;
				auto chosen = selected_armies;
				if(chosen.empty() && selected_army >= 0) chosen.push_back(selected_army);
				// FUN_141447cf0: the arrow shows for a selected army of the player's with a path; its visible length grows by
				// frame time x the path's length x NGraphics.ARROW_MOVEMENT_SPEED (2: half a second) and restarts from
				// nothing whenever the arrow is dropped.
				const auto now = std::chrono::steady_clock::now();
				const float frame_seconds = arrow_clock ? std::min(.25f, std::chrono::duration<float>(now - *arrow_clock).count()) : 0.f;
				arrow_clock = now;
				// The time is real seconds: FUN_1410d2e80 stores its frame clock's difference (+0x310 = timer - +0x718) and passes
				// it down through FUN_1410a6d00 and FUN_141321880. The arrow reaches full length in 1 / speed seconds (half a second).
				const float arrow_speed = float(cat.defines.get("NGraphics.ARROW_MOVEMENT_SPEED", 2.0));
				std::unordered_map<int, float> kept;
				const unsigned player = frontend.playing_country();
				for(const int a : chosen) {
					if(a < 0 || size_t(a) >= cat.armies.size()) continue;
					auto const& army = cat.armies[a];
					if(army.path.empty() || army.units.empty() || !player || army.owner != player) continue;
					std::vector<glm::vec2> points;
					const glm::vec2 at = army_visual_at(army);
					const auto first = preview_army_anchor(cat, army, army.path.front());
					if(at.x < 0.f || first.x < 0.f) continue;
					// arrow.shader: the arrow starts at the model; vProgress_MoveArmy.y, the day-by-day progress toward the next
					// province, shows the "passed" (filled) half of the texture, .w the divider at that province.
					float progress = army.progress;
					if(army.state == preview_army::activity::moving) {
						auto& [seen, gain] = arrow_progress.try_emplace(a, army.progress, 0.f).first->second;
						if(army.progress != seen) { gain = army.progress > seen ? army.progress - seen : 0.f; seen = army.progress; }
						if(clock.running && clock.speed >= 1 && clock.speed <= preview_clock::periods.size()) {
							const float share = std::clamp(float(clock.elapsed.count()) / float(preview_clock::periods[clock.speed - 1]), 0.f, 1.f);
							progress += share * gain;
						}
					} else arrow_progress.erase(a);
					const float walked = army.state == preview_army::activity::moving && army.travel_days > 0.f ?
						std::clamp(progress / army.travel_days, 0.f, 1.f) : 0.f;
					points.push_back(at * pose.size);
					for(const auto p : army.path) {
						const auto q = preview_army_anchor(cat, army, p);
						if(q.x >= 0.f) points.push_back(q * pose.size);
					}
					const float next = glm::length((first - at) * pose.size);
					const float passed = walked * next;
					auto& mesh = arrows[army.state == preview_army::activity::retreating ? 1 : 0];
					const size_t from = mesh.size();
					preview_move_arrows::append(mesh, points, next, passed, unsigned(pose.size.x));
					if(mesh.size() == from) continue;
					const float total = mesh.back().length;
					const auto grown = arrow_growth.find(a);
					const float shown = instant_arrows ? total : std::min(total, (grown != arrow_growth.end() ? grown->second : 0.f) + frame_seconds * total * arrow_speed);
					kept[a] = shown;
					for(size_t v = from; v < mesh.size(); ++v) mesh[v].length = shown;
				}
				arrow_growth = std::move(kept);
				draw_calls += move_arrows.draw(pose, camera.pos, displacement, relief.subdivisions(), vertical_clip, arrows);
			}
		}
		if(clip_with_stencil) {
			glDisable(GL_STENCIL_TEST);
			glStencilMask(~0u);
			glStencilFunc(GL_ALWAYS, 0, ~0u);
		}
		models.clear_draw_stats();
		const bool close_models = show_models && detailed_view();
		const bool buildings = sites && close_models && !frontend.in_main_menu();
		const bool ground_objects = close_models && show_ground_objects && !flat_mode() && !data.catalog.ground_objects.empty();
		const bool all_foliage = terrain_mix >= .5f;
		// Trees stand only in the terrain map mode (by the owner's observation of EU4: none in the political, trade or any
		// other mode).
		const bool foliage = show_models && show_vegetation && !flat_mode() && all_foliage && !data.catalog.foliage.empty();
		// Province flags and capital crowns are drawn in a second pass after the province names, which EU4 draws them over.
		// The boats ride the routes, so they show where the routes do (below DRAW_TRADEROUTES_CUTOFF).
		const bool route_view = [&] {
			const auto eye = eu4_camera_height();
			return !eye || *eye < (map_mode == preview_map_mode::trade ? camera_settings.trade_routes_cutoff : camera_settings.routes_cutoff);
		}();
		const auto boats_in_view = visible_trade_boats(state.map_state.map_data.size_x, state.map_state.map_data.size_y);
		trade_boat_probe = {unsigned(boats_in_view.size()), buildings, route_view};
		if(trade_node_markers.empty() && map_mode == preview_map_mode::trade) trade_node_markers = build_trade_node_markers();
		// EU4 draws model shadows only with the camera below NGraphics.DRAW_SHADOWS_CUTOFF (FUN_1410a55c0: the shadow pass
		// runs while the camera's height, +0x1b4, is under the define and the shadows setting, +0x143, is on), in the same
		// map-height units as DRAW_DETAILED_CUTOFF. Synthetic maps have no EU4 camera scale and keep their shadows.
		// The shadows setting: EU4's settings.txt `shadows`, kept in Mercator's own settings file (preview_graphics_settings).
		const bool model_shadows = graphics.shadows && (data.synthetic || (pose.perspective ? pose.distance * pose.cosine + pose.focus_height + pose.eu4_ground
			: pose.overhead_eye_height(camera.zoom)) * 2048.f / pose.size.y < float(data.catalog.defines.get_int("NGraphics.DRAW_SHADOWS_CUTOFF", 500)));
		const auto draw_models = [&](int flag_pass) {
			const auto object_bounds = pose.visible_bounds(displacement * relief.peak(), ground_objects ? 120.f : 80.f);
			preview_mesh_scene scene{object_bounds, camera.pos, buildings, ground_objects, foliage, all_foliage, finest_foliage,
				use_tree_tint ? tree_tint : 0, use_tree_geography ? drawn_terrain_palette : 0, tree_season,
				data.catalog.foliage_calendar.column(date), seasonal_mix, winter_amount};
			scene.flag_pass = flag_pass;
			scene.time = wave_time;
			scene.shadows = model_shadows;
			scene.army_hidden = [this](uint16_t p) { return units_hidden_by_map_mode() || (visibility.active() && visibility.unseen(p)); };
			if(flag_pass != 2 && buildings && route_view) scene.trade_boats = boats_in_view;
			if(flag_pass != 2 && close_models && map_mode == preview_map_mode::trade)
				scene.trade_boats.insert(scene.trade_boats.end(), trade_node_markers.begin(), trade_node_markers.end());
			scene.army_at = army_model_at;
			scene.selected_armies = selected_armies.empty() && selected_army >= 0 ? std::vector<int>{selected_army} : selected_armies;
			draw_calls += models.draw(data.catalog, [&](glm::vec2 uv, int margin) -> std::optional<glm::vec3> {
				if(has_visibility && visibility.concealed(province_at(uv))) return std::nullopt;
				const auto delta = map_displacement(uv, pose);
				if(glm::any(glm::lessThan(delta, object_bounds[0])) || glm::any(glm::greaterThan(delta, object_bounds[1])))
					return std::nullopt;
				const float elevation = displacement > 0.f ? displacement * relief.at(glm::mod(uv.x, 1.f), uv.y) : 0.f;
				const glm::vec3 world(delta, elevation);
				const auto pixel = pose.screen(world);
				if(pixel.x < -margin || pixel.y < -margin || pixel.x > width + margin || pixel.y > height + margin)
					return std::nullopt;
				return pose.perspective ? world : glm::vec3(pixel, 0.f);
			}, [&](glm::vec2 uv) {
				const auto ground = relief.surface(uv.x, uv.y);
				return displacement * glm::vec2(ground.y, ground.z) / pose.size;
			}, [&](auto const& path) {
				uint32_t texture_width = 0, texture_height = 0;
				return load_preview_dds(path, texture_width, texture_height);
			}, pose, scene);
		};
		begin_section("draw: markers, labels, overlays");
		glDisable(GL_DEPTH_TEST);
		if((markers || sites) && marker_program) draw_markers(pose);
		// Country names give way to province names below NGraphics.DRAW_DETAILED_CUTOFF (FUN_1410a59a0: with the eye
		// height, camera +0x680, at or above the cutoff the country-name fade (+0x63c) rises and the province-name fade
		// (+0x640) falls, and the reverse below it); advance_visuals steps the fades. The province-name fade is also the fog
		// of war's strength, so its target (fog_target) is kept whether or not names are drawn.
		const float eye_height = (pose.perspective ? pose.distance * pose.cosine + pose.focus_height + pose.eu4_ground
			: pose.overhead_eye_height(camera.zoom)) * 2048.f / pose.size.y;
		const float detailed_cutoff = float(data.catalog.defines.get_int("NGraphics.DRAW_DETAILED_CUTOFF", 400));
		// Synthetic maps have no EU4 camera scale (the height conversion assumes a 2048-row map), so their fog stays on.
		fog_target = !data.synthetic && eye_height >= detailed_cutoff ? 0.f : 1.f;
		if(captions && !frontend.in_main_menu() && (!flat_mode() || map_mode == preview_map_mode::countries)) {
			refresh_territory_labels();
			const auto& owners_raster = state.map_state.map_data;
			country_name_target = 1.f - fog_target;
			province_name_target = fog_target;
			const float name_opacity = ease_name_fades ? country_name_fade : country_name_target;
			if(const bool want = map_mode == preview_map_mode::dynasty; want != dynasty_labels) {
				dynasty_labels = want;
				refresh_label_groups();
			}
			draw_calls += labels.draw(data.catalog, [&](glm::vec2 at) { return screen_point(at.x, at.y, pose); },
				[&](int x, int y) {
					const auto px = unsigned((x % int(owners_raster.size_x) + int(owners_raster.size_x)) % int(owners_raster.size_x));
					if(y < 0 || unsigned(y) >= owners_raster.size_y) return 0u;
					const auto id = owners_raster.province_id_map[size_t(y) * owners_raster.size_x + px];
					if(id && first_water && id >= first_water)
						return id < data.catalog.lakes.size() && data.catalog.lakes[id] ? preview_label_lake : preview_label_water;
					const unsigned owner = id && (!first_water || id < first_water) && id < data.catalog.political_colors.size() && !visibility.target_unexplored(id) &&
						(data.catalog.political_colors[id] >> 24) ? data.catalog.owners[id] : 0u;
					return dynasty_labels && owner < label_group.size() ? label_group[owner] : owner;
				}, glm::ivec2(owners_raster.size_x, owners_raster.size_y), {camera.pos, camera.zoom, displacement, pose.pixels_per_texel,
					width, height, controls.scale(14), 0, pose.perspective,
					!pose.perspective || (pose.sine == 0.f && displacement == 0.f)}, name_opacity);
			const float province_opacity = ease_name_fades ? province_name_fade : province_name_target;
			draw_calls += labels.draw_province_names(data.catalog, [&](glm::vec2 at) { return screen_point(at.x, at.y, pose); },
				[&](int x, int y) -> size_t {
					const auto px = unsigned((x % int(owners_raster.size_x) + int(owners_raster.size_x)) % int(owners_raster.size_x));
					return owners_raster.province_id_map[size_t(y) * owners_raster.size_x + px];
				}, glm::ivec2(owners_raster.size_x, owners_raster.size_y), {camera.pos, camera.zoom, displacement, pose.pixels_per_texel,
					width, height, controls.scale(14), 0, pose.perspective,
					!pose.perspective || (pose.sine == 0.f && displacement == 0.f)}, province_opacity);
		}
		// Every model stands over the map names (the owner's call, 2026-12-16: names sat across units and cities).
		begin_section("draw: models");
		if(buildings || ground_objects || foliage) draw_models(1);
		glDisable(GL_DEPTH_TEST);
		if(buildings) {
			draw_models(2);
			glDisable(GL_DEPTH_TEST);
		}
		if(has_visibility) {
			glActiveTexture(GL_TEXTURE26);
			glBindTexture(GL_TEXTURE_2D, visibility_scene);
			if(visibility_scene_size != glm::ivec2(width, height)) {
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
				visibility_scene_size = {width, height};
			}
			glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, dock(), width, height);
			if(pose.perspective) {
				glEnable(GL_DEPTH_TEST);
				glDepthFunc(GL_LESS);
				glClear(GL_DEPTH_BUFFER_BIT);
			}
			glUseProgram(visibility_program);
			glUniform1i(glGetUniformLocation(visibility_program, "height_grid"), 5);
			glUniform1i(glGetUniformLocation(visibility_program, "height_sections"), GLint(relief.subdivisions()));
			glUniform1f(glGetUniformLocation(visibility_program, "relief_amount"), displacement);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, raster.textures[0]);
			glActiveTexture(GL_TEXTURE5);
			glBindTexture(GL_TEXTURE_2D, relief.handle());
			glUniform1i(glGetUniformLocation(visibility_program, "province_raster"), 0);
			glUniform1i(glGetUniformLocation(visibility_program, "visibility"), 13);
			glUniform1i(glGetUniformLocation(visibility_program, "visibility_scene"), 26);
			glUniform1i(glGetUniformLocation(visibility_program, "visibility_noise"), 27);
			glUniform1i(glGetUniformLocation(visibility_program, "has_visibility_noise"), snow_noise != 0);
			glUniform1i(glGetUniformLocation(visibility_program, "dock_pixels"), dock());
			glUniform1f(glGetUniformLocation(visibility_program, "visibility_weight"), visibility.weight());
			glUniform1f(glGetUniformLocation(visibility_program, "visibility_time"), wave_time);
			// vFoWOpacity_Time.x: FUN_1410a59a0 copies the province-name fade (+0x640) into +0xfc, which FUN_1412db0c0
			// writes as the fog's opacity, so the fog of war fades out with the province names above DRAW_DETAILED_CUTOFF.
			glUniform1f(glGetUniformLocation(visibility_program, "visibility_opacity"),
				ease_name_fades ? fog_fade : fog_target);
			glActiveTexture(GL_TEXTURE27);
			glBindTexture(GL_TEXTURE_2D, snow_noise);
			glActiveTexture(GL_TEXTURE13);
			glBindTexture(GL_TEXTURE_2D, visibility_texture);
			draw_map_mesh(visibility_program, pose, limits);
			glDisable(GL_DEPTH_TEST);
		}
		// EU4 grades the finished map scene (restorescene.shader) after every map surface has applied its own fog of war
		// (GetFoW inside pdxmap, pdxwater, border, river, pdxmesh and mapname shaders), so the grade runs after the names,
		// the second model pass and the fog; unit counters and the interface come after it.
		if(restore_scene) {
			scene_restore.draw(pose, dock(), camera.pos.y, equator, seasons, season, restore_profiles && scene_profiles);
			++draw_calls;
		}
		begin_section("draw: counters and map icons");
		// EU4's fort map icons (FUN_14132ab20), under the unit counters (the owner saw towers cutting off army shields), only in the political map mode (mm_2_political shows Poitou's and Lyonnais'
		// towers; no other mode does): a province of the player's with a fort (+0x2dd8, or a level +0x2ddc/+0x2de0 above 0)
		// shows GFX_fort_mapicon while its anchor's depth is within [0.85, 0.995] (FUN_14132e300 with DAT_141dc15dc,
		// DAT_141dc15f4), unscaled. FUN_141226f20's frame: 1 (grey tower) for a fort building, 3 for a level without one,
		// 2 or 3 when mothballed (+0x8f4 == 2). The anchor is the graphics object's +0x510 point; taken as the province's
		// unit position (positions.txt), measured against mm_2_political, not traced. Not yet: the subject, ally and
		// selected-army branches (country +0x1bc0, +0x1b88 lists; the selected army's prev_no_zoc_icon).
		if(frontend.active && map_mode == preview_map_mode::political && pose.perspective) {
			auto const& catalog = data.catalog;
			const unsigned player = frontend.playing_country();
			const auto texels = map_size_texels();
			const float near_plane = pose.near_plane, far_plane = pose.far_plane;
			std::vector<std::pair<POINT, unsigned>> forts;
			for(unsigned id = 1; player && id < catalog.province_profiles.size() && id < catalog.owners.size(); ++id) {
				if(catalog.owners[id] != player) continue;
				auto const& profile = catalog.province_profiles[id];
				if(profile.fort_level <= 0.0) continue;
				if(id >= catalog.army_positions.size() || catalog.army_positions[id].x < 0.f) continue;
				if(visibility.active() && visibility.target_unexplored(uint16_t(id))) continue;
				const glm::vec2 uv = catalog.army_positions[id];
				const float rise = terrain_amount() * map_icon_height(uv.x * texels.x);
				const glm::vec3 at(map_displacement(uv, pose), rise);
				const float view = pose.view_depth(at);
				if(view <= 0.f) continue;
				const float depth = far_plane / (far_plane - near_plane) * (1.f - near_plane / view);
				if(depth < 0.85f || depth > 0.995f) continue;
				const bool mothballed = id < catalog.fort_mothballed.size() && catalog.fort_mothballed[id];
				const unsigned frame = mothballed ? 2u : profile.fort_buildings > 0.0 ? 0u : 2u;
				const auto point = pose.screen(at);
				forts.emplace_back(POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))}, frame);
			}
			frontend.draw_fort_icons(width, height, forts);
		}
		// EU4's unit counters under each army: wherever the unit models are drawn, and in the campaign.
		if(frontend.active && sites && show_models && detailed_view() && !units_hidden_by_map_mode()) {
			std::vector<std::pair<unsigned, POINT>> placed;
			// Counters of stacks sharing a province step down so each stays readable.
			const auto slots = preview_army_slots(data.catalog);
			// Armies in a battle share EU4's battle icon (combat_mapicon) at the battle, centred between their positions.
			std::vector<std::pair<unsigned, POINT>> battles_placed;
			for(size_t i = 0; i < data.catalog.battles.size(); ++i) {
				auto const& b = data.catalog.battles[i];
				if(b.over || b.attacker.armies.empty() || b.defender.armies.empty()) continue;
				if(visibility.active() && visibility.unseen(b.province)) continue;
				if(!counter_in_depth(army_visual_at(data.catalog.armies[b.attacker.armies.front()]), pose)) continue;
				const auto attacker_at = army_screen_point(data.catalog.armies[b.attacker.armies.front()]);
				const auto defender_at = army_screen_point(data.catalog.armies[b.defender.armies.front()]);
				if(attacker_at && defender_at) battles_placed.emplace_back(unsigned(i), POINT{(attacker_at->x + defender_at->x) / 2, (attacker_at->y + defender_at->y) / 2});
			}
			for(size_t i = 0; i < data.catalog.armies.size(); ++i) {
				auto const& army = data.catalog.armies[i];
				if(army.units.empty()) continue;
				if(army.battle < data.catalog.battles.size() && !data.catalog.battles[army.battle].over) continue;
				if(visibility.active() && visibility.unseen(army.location)) continue;
				if(!counter_in_depth(army_visual_at(army), pose)) continue;
				if(auto point = army_screen_point(army)) {
					point->y += long(slots[i]) * controls.scale(22);
					placed.emplace_back(unsigned(i), *point);
				}
			}
			const unsigned player = frontend.playing_country();
			const auto at_war = [&](unsigned owner) { return player && preview_at_war(data.catalog, player, owner); };
			// The blue counters: the player's call_to_arms_friends, its allies and subjects (France's 1444 list).
			const auto friendly = [&](unsigned owner) {
				return player && owner < data.catalog.countries.size() && (data.catalog.countries[owner].overlord == player ||
					preview_allied(data.catalog, player, owner));
			};
			frontend.draw_army_counters(width, height, data.catalog, placed, at_war, friendly);
			frontend.draw_battle_counters(width, height, data.catalog, battles_placed, at_war);
		}
		// EU4's trade map mode modifier icons (FUN_141336f90): each province modifier with a positive trade_efficiency,
		// province_trade_power_value, province_trade_power_modifier, trade_goods_size, trade_goods_size_modifier, trade_value
		// or trade_value_modifier (modifier indexes 0xe, 0xf, 0x10, 0x14, 0x15, 0x65, 0x70), at the province's map anchor
		// (+0x7c) two units above max(terrain, sea level) (DAT_141dc1728). Not yet: modifiers other than the province's permanent
		// ones (timed event and triggered modifiers).
		if(frontend.active && map_mode == preview_map_mode::trade) {
			static constexpr std::array<std::string_view, 7> trade_effects{"trade_efficiency", "province_trade_power_value",
				"province_trade_power_modifier", "trade_goods_size", "trade_goods_size_modifier", "trade_value", "trade_value_modifier"};
			auto const& catalog = data.catalog;
			const auto texels = map_size_texels();
			std::vector<std::tuple<unsigned, POINT, std::vector<std::string>>> icons;
			for(unsigned id = 1; id < catalog.province_profiles.size() && id < catalog.source_ids.size(); ++id) {
				const auto source = catalog.source_ids[id];
				if(source >= catalog.province_centroids.size() || catalog.province_centroids[source].x < 0.f) continue;
				// Map icons show through the fog of war; only terra incognita hides them (EU4 mm_3_trade shows London's under fog).
				if(visibility.active() && visibility.target_unexplored(uint16_t(id))) continue;
				auto const& profile = catalog.province_profiles[id];
				std::vector<std::string> pictures;
				// A centre of trade (+0x960) comes first: FUN_14122a9c0 sets the sprite FUN_141223160 names,
				// GFX_center_of_trade_map_<coastal|inland>_<level> (interface/centers_of_trade.gfx).
				if(profile.center_of_trade)
					pictures.push_back(std::string("GFX_center_of_trade_map_") + (profile.coastal ? "coastal_" : "inland_") +
						std::to_string(profile.center_of_trade));
				for(size_t i = 0; i < profile.modifiers.size(); ++i) {
					const auto effects = catalog.named_modifiers.find(profile.modifiers[i]);
					if(effects == catalog.named_modifiers.end()) continue;
					const bool trade = std::ranges::any_of(effects->second, [&](auto const& effect) {
						return effect.second > 0 && std::ranges::find(trade_effects, effect.first) != trade_effects.end();
					});
					if(!trade) continue;
					const auto& picture = i < profile.modifier_pictures.size() ? profile.modifier_pictures[i] : std::string{};
					pictures.push_back(picture.empty() ? std::string("GFX_idea_unknown") : picture);
				}
				if(pictures.empty()) continue;
				const glm::vec2 uv = catalog.province_centroids[source] / texels;
				const float amount = terrain_amount();
				const float rise = amount * map_icon_height(catalog.province_centroids[source].x);
				const auto point = pose.screen(glm::vec3(map_displacement(uv, pose), rise));
				icons.emplace_back(id, POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))},
					std::move(pictures));
			}
			frontend.draw_trade_modifier_icons(width, height, icons);
		}
		// EU4's trade node panels (FUN_141336550, called from FUN_14132b650 in the trade map mode): at the node location's
		// trade position moved by DAT_141dc1a30 (-2) on both map axes. The big panel where the player has trade power there
		// (the country-in-node record's clamp(+0x4c x +0x44 / 1000, 0, +0x48) + +0x54 - +0x50), else the small one.
		// influence: that power with 2, 1 or 0 decimals below 10, below 100 or above, then " (" its share of the node's
		// power (+200) in whole percent "%)". total_value: the node's value (the incoming flows +0xf0 plus +0xb4 - +0xbc);
		// the big panel adds the coin. Its decimals (0.62, 4.9, 7.0 on mm_3_trade: two significant figures) are measured.
		// Not yet: the potential bar, the port icon and FUN_140b58e90's bracketed part of the value.
		frontend.clear_map_icon_hits();
		if(frontend.active && map_mode == preview_map_mode::trade) {
			auto const& catalog = data.catalog;
			const unsigned player = frontend.playing_country();
			const auto texels = map_size_texels();
			std::vector<uint16_t> compact_of(catalog.trade_positions.size());
			for(size_t id = 1; id < catalog.source_ids.size(); ++id)
				if(catalog.source_ids[id] < compact_of.size()) compact_of[catalog.source_ids[id]] = uint16_t(id);
			const auto power_text = [](double v) {
				wchar_t b[32];
				std::swprintf(b, 32, v < 10 ? L"%.2f" : v < 100 ? L"%.1f" : L"%.0f", v);
				return std::wstring(b);
			};
			const auto value_text = [](double v) {
				wchar_t b[32];
				std::swprintf(b, 32, v < 1 ? L"%.2f" : v < 10 ? L"%.1f" : L"%.0f", v);
				return std::wstring(b);
			};
			const auto shown = size_t(std::max(0, catalog.defines.get_int("NDiplomacy.MAX_TRADE_NODE_FLAGS_SHOWN", 5)));
			// FUN_14132e300's depth rule, as for the goods icons: hidden past 0.995, shrunk to half between 0.976 and 0.995.
			// The fade's alpha is not applied to the panels yet. Measured: mm_3_trade's Champagne panel is 0.65 of its size.
			const float near_plane = pose.near_plane, far_plane = pose.far_plane;
			const auto depth_scale = [&](glm::vec3 at) -> std::optional<float> {
				const float view = pose.view_depth(at);
				if(view <= 0.f) return std::nullopt;
				const float depth = far_plane / (far_plane - near_plane) * (1.f - near_plane / view);
				if(depth < 0.f || depth > 0.995f) return std::nullopt;
				return depth > 0.976f ? (1.f - (depth - 0.976f) / 0.019f) * 0.5f + 0.5f : 1.f;
			};
			const auto home = player && player < catalog.countries.size() && catalog.countries[player].capital < catalog.province_profiles.size() ?
				catalog.province_profiles[catalog.countries[player].capital].trade_node_index : uint16_t(0);
			std::vector<decltype(frontend)::trade_node_panel> panels;
			for(size_t node = 1; node < catalog.trade_node_location.size(); ++node) {
				const auto original = catalog.trade_node_location[node];
				if(original >= catalog.trade_positions.size() || catalog.trade_positions[original].x < 0.f) continue;
				const auto id = compact_of[original];
				if(!id || (visibility.active() && visibility.target_unexplored(id))) continue;
				decltype(frontend)::trade_node_panel node_panel;
				node_panel.node = unsigned(node);
				const auto anchor = catalog.trade_positions[original] + glm::vec2(-2.f, 2.f);
				const glm::vec2 uv = anchor / texels;
				const float rise = terrain_amount() * map_icon_height(anchor.x);
				const glm::vec3 at3(map_displacement(uv, pose), rise);
				const auto fade = pose.perspective ? depth_scale(at3) : std::optional<float>(1.f);
				if(!fade) continue;
				node_panel.scale = *fade;
				node_panel.port = node == home;
				const auto point = pose.screen(at3);
				node_panel.at = POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))};
				node_panel.inland = node < catalog.trade_node_inland.size() && catalog.trade_node_inland[node];
				const double value = node < catalog.trade_node_value.size() ? catalog.trade_node_value[node] : 0.0;
				std::vector<std::pair<double, unsigned>> ranked;
				double total = 0, mine = 0;
				if(node < catalog.trade_node_power.size())
					for(auto const& [holder, power] : catalog.trade_node_power[node]) {
						total += power;
						if(holder == player) mine = power;
						if(power > 0) ranked.emplace_back(power, holder);
					}
				std::ranges::sort(ranked, [](auto const& a, auto const& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
				for(size_t i = 0; i < ranked.size() && i < shown; ++i) node_panel.flags.push_back(ranked[i].second);
				node_panel.big = player && mine > 0;
				if(node_panel.big) {
					node_panel.influence = power_text(mine) + L" (" + std::to_wstring(std::lround(total > 0 ? 100.0 * mine / total : 0.0)) + L"%)";
					node_panel.value = value_text(value) + L"\u00a4";
					if(player < catalog.countries.size())
						node_panel.merchant = std::ranges::any_of(catalog.countries[player].merchants_placed, [&](auto const& m) { return m.node == node; });
					for(auto const& fleet : catalog.armies)
						if(fleet.navy && fleet.owner == player && fleet.protect_trade && fleet.location < catalog.province_profiles.size() &&
							catalog.province_profiles[fleet.location].trade_node_index == node)
							node_panel.ships += unsigned(fleet.units.size());
				} else node_panel.value = value_text(value);
				panels.push_back(std::move(node_panel));
			}
			// The branch panels (see draw_trade_branch_panels), drawn before the node panels so those stay on top. The anchor is
			// the route object's +0xc8 point, taken as the link's first control point (common/tradenodes control); not traced.
			// The value is what the link carries, (node value - retained) x the link's share; EU4's +0x10 also holds the 5%
			// a steered link adds (+0x14), which this leaves out.
			std::vector<decltype(frontend)::trade_branch_panel> branches;
			std::unordered_map<uint64_t, glm::vec2> link_anchor;
			for(auto const& curve : catalog.trade_route_curves)
				if(!curve.control.empty()) link_anchor.emplace(uint64_t(curve.from) << 32 | curve.to, curve.control.front());
			for(size_t node = 1; node < catalog.trade_outgoing.size() && node < catalog.trade_node_location.size(); ++node) {
				const auto original = catalog.trade_node_location[node];
				if(original >= compact_of.size()) continue;
				const auto id = compact_of[original];
				if(!id || (visibility.active() && visibility.target_unexplored(id))) continue;
				auto const& out = catalog.trade_outgoing[node];
				const double value = node < catalog.trade_node_value.size() ? catalog.trade_node_value[node] : 0.0;
				const double kept = node < catalog.trade_node_retained.size() ? catalog.trade_node_retained[node] : 0.0;
				for(size_t k = 0; k < out.size() && k < 63; ++k) {
					if(out[k] >= catalog.trade_node_location.size()) continue;
					const auto found = link_anchor.find(uint64_t(original) << 32 | catalog.trade_node_location[out[k]]);
					if(found == link_anchor.end()) continue;
					decltype(frontend)::trade_branch_panel branch;
					branch.node = unsigned(node);
					branch.link = unsigned(k);
					const glm::vec2 uv = found->second / texels;
					const float rise = terrain_amount() * map_icon_height(found->second.x);
					const glm::vec3 at3(map_displacement(uv, pose), rise);
					const auto fade = pose.perspective ? depth_scale(at3) : std::optional<float>(1.f);
					if(!fade) continue;
					branch.scale = *fade;
					const auto point = pose.screen(at3);
					branch.at = POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))};
					const double share = node < catalog.trade_node_split.size() && k < catalog.trade_node_split[node].size() ? catalog.trade_node_split[node][k] : 0.0;
					const auto thousandths = std::llround(std::max(0.0, value - kept) * share * 1000.0);
					wchar_t b[32];
					std::swprintf(b, 32, L"%lld.%02lld", thousandths / 1000, thousandths % 1000 / 10);
					branch.income = b;
					std::vector<std::pair<double, unsigned>> directors;
					for(unsigned c = 1; c < catalog.countries.size(); ++c)
						for(auto const& m : catalog.countries[c].merchants_placed)
							if(m.node == node && m.steer && !m.days_left && (m.direction == k || out.size() < 2)) {
								double power = 0;
								if(node < catalog.trade_node_power.size())
									if(const auto f = catalog.trade_node_power[node].find(c); f != catalog.trade_node_power[node].end()) power = f->second;
								directors.emplace_back(power, c);
								if(c == player) branch.steer_frame = 1;
							}
					std::ranges::sort(directors, [](auto const& a, auto const& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
					for(auto const& d : directors) branch.directors.push_back(d.second);
					branches.push_back(std::move(branch));
				}
			}
			frontend.draw_trade_branch_panels(width, height, catalog, branches);
			frontend.draw_trade_node_panels(width, height, catalog, panels);
		}
		// EU4's trade goods map icons (FUN_141329d80 -> FUN_14132e860), in the trade goods map mode: every land province that
		// is not wasteland (+0x228 bit 8 set, +0x229 bit 8 clear) shows its good's frame (+0x78) at the anchor FUN_140a412b0
		// gives, the integer pixel mean (+0x7c) at max(terrain x 0.2, 19) + 2. FUN_14132e300 shows it only while the
		// point's depth (FUN_14132e210, z / w under the 5 - 4000 projection) is within [0, 0.995] (DAT_141dc15f4); past
		// 0.976 (DAT_141dc15ec) f = 1 - (depth - 0.976) / 0.019 (DAT_141dc14fc) shrinks it to 0.5 f + 0.5 (DAT_141d99d94)
		// and fades it to 0.95 f + 0.05 (DAT_141dc15e8, DAT_141dc151c). Not modelled: the picked-good view (the
		// +0x7484 branch), which hides other goods' icons.
		// The religion map mode's cardinal icons (FUN_14132db70 -> FUN_141337c90 type 0x1a, mapicons.gui "cardinal_mapicon"):
		// a province holding a cardinal (+0x848) shows GFX_cardinal_icon at the anchor FUN_140a412b0 gives (the goods
		// icons' anchor), placed and faded by FUN_14132e300 as they are. The icon is enabled by the map mode's icon flags
		// (bit 56); that the religion mode is the one setting it is observed in EU4, the flag table is not traced.
		if(frontend.active && map_mode == preview_map_mode::religions && pose.perspective) {
			auto const& catalog = data.catalog;
			const auto texels = map_size_texels();
			const float near_plane = pose.near_plane, far_plane = pose.far_plane;
			std::vector<std::tuple<unsigned, POINT, unsigned, float, unsigned>> icons;
			for(const auto id : catalog.cardinals) {
				if(!id || id >= catalog.source_ids.size()) continue;
				const auto source = catalog.source_ids[id];
				if(source >= catalog.province_centroids.size() || catalog.province_centroids[source].x < 0.f) continue;
				if(visibility.active() && visibility.target_unexplored(id)) continue;
				const glm::vec2 uv = catalog.province_centroids[source] / texels;
				const float rise = terrain_amount() * map_icon_height(catalog.province_centroids[source].x);
				const glm::vec3 at(map_displacement(uv, pose), rise);
				const float view = pose.view_depth(at);
				if(view <= 0.f) continue;
				const float depth = far_plane / (far_plane - near_plane) * (1.f - near_plane / view);
				if(depth < 0.f || depth > 0.995f) continue;
				float scale = 1.f, alpha = 1.f;
				if(depth > 0.976f) {
					const float f = 1.f - (depth - 0.976f) / 0.019f;
					scale = f * 0.5f + 0.5f;
					alpha = f * 0.95f + 0.05f;
				}
				const auto point = pose.screen(at);
				icons.emplace_back(id, POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))},
					0u, scale, unsigned(std::lround(alpha * 255.f)));
			}
			frontend.draw_goods_icons(width, height, icons, "GFX_cardinal_icon", 48.f);
		}
		if(frontend.active && map_mode == preview_map_mode::goods && pose.perspective) {
			auto const& catalog = data.catalog;
			const auto texels = map_size_texels();
			const float near_plane = pose.near_plane, far_plane = pose.far_plane;
			std::vector<std::tuple<unsigned, POINT, unsigned, float, unsigned>> icons;
			for(unsigned id = 1; id < catalog.province_profiles.size() && id < catalog.source_ids.size(); ++id) {
				if(id < catalog.water_province.size() && catalog.water_province[id]) continue;
				if(id < catalog.impassable.size() && catalog.impassable[id]) continue;
				auto const& profile = catalog.province_profiles[id];
				if(!profile.goods_icon) continue;
				const auto source = catalog.source_ids[id];
				if(source >= catalog.province_centroids.size() || catalog.province_centroids[source].x < 0.f) continue;
				if(visibility.active() && visibility.target_unexplored(uint16_t(id))) continue;
				const glm::vec2 uv = catalog.province_centroids[source] / texels;
				const float amount = terrain_amount();
				const float rise = amount * map_icon_height(catalog.province_centroids[source].x);
				const glm::vec3 at(map_displacement(uv, pose), rise);
				const float view = pose.view_depth(at);
				if(view <= 0.f) continue;
				const float depth = far_plane / (far_plane - near_plane) * (1.f - near_plane / view);
				if(depth < 0.f || depth > 0.995f) continue;
				float scale = 1.f, alpha = 1.f;
				if(depth > 0.976f) {
					const float f = 1.f - (depth - 0.976f) / 0.019f;
					scale = f * 0.5f + 0.5f;
					alpha = f * 0.95f + 0.05f;
				}
				const auto point = pose.screen(at);
				icons.emplace_back(id, POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))},
					profile.goods_icon - 1, scale, unsigned(std::lround(alpha * 255.f)));
			}
			frontend.draw_goods_icons(width, height, icons);
		}
		draw_selection_box();
		// "Show on map" texts over their provinces, under the interface.
		if(frontend.active && frontend.playing_country()) {
			frontend.sync_map_texts(data.catalog);
			std::vector<std::pair<size_t, POINT>> placed;
			if(!frontend.map_texts.empty()) {
				const auto text_pose = camera_pose();
				const auto texels = map_size_texels();
				auto const& centroids = data.catalog.province_centroids;
				for(size_t i = 0; i < frontend.map_texts.size(); ++i) {
					const auto id = frontend.map_texts[i].province;
					if(id >= data.catalog.source_ids.size()) continue;
					const auto province = data.catalog.source_ids[id];
					if(province >= centroids.size() || centroids[province].x < 0.f) continue;
					const glm::vec2 uv = centroids[province] / texels;
					const auto point = text_pose.screen(glm::vec3(map_displacement(uv, text_pose), terrain_amount() * map_icon_height(centroids[province].x)));
					placed.emplace_back(i, POINT{LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))});
				}
			}
			frontend.draw_map_texts(width, height, placed);
		}
		begin_section("draw: interface");
		if(frontend.active && frontend.playing_country() != alerts_player) {
			alerts_player = frontend.playing_country();
			refresh_alerts();
		}
		if(frontend.active) frontend.draw_alerts(width, height, data.catalog);
		if(frontend.active) {
			frontend.set_map_texels(map_size_texels()); // colonial range in the province view's colonist button
			frontend.draw(width, height, data.catalog, country, selected, ui_date, terrain, terrain_available(), clock.running, clock.speed, map_mode,
				state.map_state.pos);
			// The message log above the panels: it only shows while hovered (draw_message_log).
			POINT cursor{-1, -1};
			if(GetCursorPos(&cursor)) ScreenToClient(hwnd, &cursor);
			frontend.draw_message_log(width, height, data.catalog, cursor);
			++draw_calls;
		}
	}
	void draw_markers(preview_camera const& pose) {
		marker_points.clear();
		const auto add = [&](glm::vec2 pos, float type, int dy) {
			if(visibility.active() && visibility.concealed(province_at(pos))) return;
			auto p = screen(pos.x, pos.y, pose);
			p.y += dy;
			if(p.x < 0 || p.x >= width || p.y < 0 || p.y >= height) return;
			marker_points.emplace_back(2.f * (p.x + .5f) / width - 1.f, 1.f - 2.f * (p.y + .5f) / height, type);
		};
		if(sites && state.map_state.zoom >= 6.f) {
			for(auto const& site : data.catalog.sites) {
				if(site.type == preview_site_type::sprawl || site.type == preview_site_type::flag || site.type == preview_site_type::crown) continue;
				if(show_models && detailed_view() && models.ready(site.model)) continue;
				add(site.position, float(site.type), site.type == preview_site_type::fort ? -controls.scale(10) : 0);
			}
		}
		if(markers) {
			for(unsigned id = 1; id < data.catalog.countries.size(); ++id) {
				const auto& entry = data.catalog.countries[id];
				if(entry.capital && data.catalog.owners[entry.capital] == id)
					add(entry.position, id == country ? 1.f : 0.f, 0);
			}
		}
		if(marker_points.empty()) return;
		glUseProgram(marker_program);
		glUniform1f(glGetUniformLocation(marker_program, "diameter"), float(controls.scale(8)));
		glUniform2f(glGetUniformLocation(marker_program, "pixel_size"), 2.f / width, 2.f / height);
		glBindVertexArray(marker_vao);
		glBindBuffer(GL_ARRAY_BUFFER, marker_vbo);
		glBufferData(GL_ARRAY_BUFFER, marker_points.size() * sizeof(glm::vec3), marker_points.data(), GL_STREAM_DRAW);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(marker_points.size()));
		++draw_calls;
		glDisable(GL_BLEND);
	}
	glm::vec2 map_displacement(glm::vec2 uv, preview_camera const& pose) const {
		auto delta = uv - state.map_state.pos;
		delta.x = glm::mod(delta.x + .5f, 1.f) - .5f;
		return delta * pose.size;
	}
	glm::vec2 screen_point(float x, float y, preview_camera const& pose) const {
		const float amount = terrain_amount();
		const float rise = amount > 0.f ? amount * relief.at(glm::mod(x, 1.f), y) : 0.f;
		return pose.screen(glm::vec3(map_displacement({x, y}, pose), rise));
	}
	POINT screen(float x, float y, preview_camera const& pose) const {
		const float amount = terrain_amount();
		const float rise = amount > 0.f ? amount * relief.at(glm::mod(x, 1.f), y) : 0.f;
		const auto point = pose.screen(glm::vec3(map_displacement({x, y}, pose), rise));
		return {LONG(std::clamp(point.x, -100000.f, 100000.f)), LONG(std::clamp(point.y, -100000.f, 100000.f))};
	}
	POINT screen(float x, float y) const { return screen(x, y, camera_pose()); }
	// Whether a unit counter at this map point shows under the camera. EU4 places map icons through FUN_14132e300, which
	// projects the point (FUN_14132e210) and drops the icon when its depth leaves the window it is given: for the unit
	// counters (FUN_1413320a0) [0, DAT_141dc15f4 = 0.995]. With EU4's camera planes (near 5, far 4000, Direct3D's 0..1
	// depth) that is about 800 map units from the eye along the view, so zooming out removes the counters (not a fade:
	// the window is destroyed). The unit models have no such cut (FUN_141326fd0). Mercator's own camera keeps them.
	bool counter_in_depth(glm::vec2 uv, preview_camera const& pose) const {
		if(!eu4_camera_height() || !pose.perspective) return true;
		static constexpr float counter_depth_limit = .995f; // DAT_141dc15f4
		const float amount = terrain_amount();
		const float rise = amount > 0.f ? amount * relief.at(glm::mod(uv.x, 1.f), uv.y) : 0.f;
		const float w = pose.view_depth(glm::vec3(map_displacement(uv, pose), rise));
		const float n = pose.near_plane, f = pose.far_plane;
		if(w <= n || f <= n) return false;
		return f / (f - n) * (1.f - n / w) <= counter_depth_limit;
	}
	void check(float x, float y, uint16_t expected, std::source_location where = std::source_location::current()) {
		const auto p = screen(x, y);
		if(const auto picked = pick(p.x, p.y); picked != expected)
			throw std::runtime_error("CPU map selection mismatch at map (" + std::to_string(x) + ", " + std::to_string(y) +
				"): expected province " + std::to_string(expected) + ", picked " + std::to_string(picked) + " (check on line " +
				std::to_string(where.line()) + ")");
		std::array<unsigned char, 4> rgba{};
		glReadPixels(p.x, dock() + height - 1 - p.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
		if(rgb(rgba[0], rgba[1], rgba[2]) != data.colors.at(expected))
			throw std::runtime_error("GPU political color mismatch for province " + std::to_string(expected));
	}
	void capture(std::filesystem::path const& path, bool with_panel = false) {
		const auto stride = (width * 3 + 3) & ~3;
		const int dock_pixels = with_panel ? dock() : 0;
		std::vector<unsigned char> pixels(size_t(stride) * (height + dock_pixels));
		glReadPixels(0, dock(), width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data() + size_t(stride) * dock_pixels);
		BITMAPFILEHEADER file{};
		BITMAPINFOHEADER bitmap{};
		file.bfType = 0x4d42;
		file.bfOffBits = sizeof(file) + sizeof(bitmap);
		file.bfSize = file.bfOffBits + DWORD(pixels.size());
		bitmap.biSize = sizeof(bitmap);
		bitmap.biWidth = width;
		bitmap.biHeight = height + dock_pixels;
		bitmap.biPlanes = 1;
		bitmap.biBitCount = 24;
		if(with_panel) capture_dock(bitmap, pixels, size_t(stride) * dock_pixels);
		std::ofstream out(path, std::ios::binary);
		out.write(reinterpret_cast<char const*>(&file), sizeof(file));
		out.write(reinterpret_cast<char const*>(&bitmap), sizeof(bitmap));
		out.write(reinterpret_cast<char const*>(pixels.data()), pixels.size());
		if(!out || glGetError() != GL_NO_ERROR) throw std::runtime_error("Frame capture failed");
	}
	void capture_dock(BITMAPINFOHEADER header, std::vector<unsigned char>& pixels, size_t dock_bytes) {
		const auto dc = CreateCompatibleDC(nullptr);
		BITMAPINFO info{};
		info.bmiHeader = header;
		info.bmiHeader.biHeight = dock();
		void* storage = nullptr;
		const auto bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &storage, nullptr, 0) : nullptr;
		if(!bitmap || !storage) {
			if(bitmap) DeleteObject(bitmap);
			if(dc) DeleteDC(dc);
			throw std::runtime_error("Could not allocate preview panel capture");
		}
		const auto previous = SelectObject(dc, bitmap);
		const RECT extent{0, 0, width, dock()};
		FillRect(dc, &extent, GetSysColorBrush(COLOR_WINDOW));
		for(const auto handle : {controls.combo, controls.owner, controls.fit, controls.fullscreen, controls.markers,
				controls.flag, panel, controls.play, controls.slower, controls.faster, controls.save, controls.load,
				controls.sites, controls.map_mode, controls.development_icon, controls.development_total, controls.country_view,
				controls.government_icon}) {
			if(!(GetWindowLongPtrW(handle, GWL_STYLE) & WS_VISIBLE)) continue;
			RECT bounds{};
			GetWindowRect(handle, &bounds);
			MapWindowPoints(HWND_DESKTOP, hwnd, reinterpret_cast<POINT*>(&bounds), 2);
			const auto saved = SaveDC(dc);
			IntersectClipRect(dc, bounds.left, bounds.top - height, bounds.right, bounds.bottom - height);
			SetViewportOrgEx(dc, bounds.left, bounds.top - height, nullptr);
			SendMessageW(handle, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND);
			if(handle == controls.combo) {
				const auto row = SendMessageW(handle, CB_GETCURSEL, 0, 0);
				const auto length = SendMessageW(handle, CB_GETLBTEXTLEN, WPARAM(row), 0);
				if(row != CB_ERR && length > 0 && length < 256) {
					wchar_t label[256]{};
					SendMessageW(handle, CB_GETLBTEXT, WPARAM(row), reinterpret_cast<LPARAM>(label));
					RECT field{controls.scale(6), 2, bounds.right - bounds.left - controls.scale(23),
						bounds.bottom - bounds.top - 2};
					FillRect(dc, &field, GetSysColorBrush(COLOR_WINDOW));
					SelectObject(dc, controls.font);
					SetBkMode(dc, TRANSPARENT);
					SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
					DrawTextW(dc, label, int(length), &field, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
				}
			}
			RestoreDC(dc, saved);
		}
		GdiFlush();
		std::memcpy(pixels.data(), storage, dock_bytes);
		SelectObject(dc, previous);
		DeleteObject(bitmap);
		DeleteDC(dc);
	}
};

void verify_contour_crossings() {
	constexpr int size = 7;
	std::array<uint16_t, size * size> cells{};
	for(int y = 0; y < size; ++y) for(int x = 0; x < size; ++x) cells[y * size + x] = x < (y < 3 ? 3 : 4) ? 1 : 2;
	const auto crossing = [&](int x, int y) {
		return contour_crossing(cells, size, size, x, y, 1, 0, cells[y * size + x], cells[y * size + (x + 1) % size]);
	};
	if(crossing(2, 2) != 152 || crossing(3, 3) != 104 || crossing(3, 5) != 128)
		throw std::runtime_error("Shallow coastline stair did not round toward its adjoining steps");
	const auto original = cells;
	for(int y = 0; y < size; ++y) for(int x = 0; x < size; ++x) cells[y * size + (x + 4) % size] = original[y * size + x];
	if(crossing(6, 2) != 152) throw std::runtime_error("A shifted coastline crossing failed to wrap at the raster seam");
	cells = original;
	cells[size + 2] = 3;
	if(crossing(2, 2) != 128) throw std::runtime_error("A three-province junction moved away from its fixed join");
	cells.fill(2);
	cells[3 * size + 3] = 1;
	if(crossing(2, 3) != 144 || crossing(3, 3) != 112)
		throw std::runtime_error("Single-texel island smoothing exceeded the narrow-feature limit");
}

std::array<uint8_t, 4> ownership_sample(preview const& view, POINT point) {
	std::array<uint8_t, 4> pixel{};
	glReadPixels(point.x, view.dock() + view.height - 1 - point.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
	return pixel;
}

int ownership_stroke(preview& view, POINT center, bool vertical, unsigned highlight) {
	std::array<std::array<uint8_t, 4>, 11> steady{};
	view.outlines = highlight != 0;
	view.country = 0;
	view.draw();
	const auto at = [center, vertical](int offset) {
		return vertical ? POINT{center.x, center.y + offset} : POINT{center.x + offset, center.y};
	};
	for(int i = -5; i <= 5; ++i) steady[size_t(i + 5)] = ownership_sample(view, at(i));
	view.outlines = true;
	view.country = highlight;
	view.draw();
	int strongest = 0;
	for(int i = -5; i <= 5; ++i) {
		const auto pixel = ownership_sample(view, at(i));
		const auto& before = steady[size_t(i + 5)];
		int delta = 0;
		for(unsigned channel = 0; channel < 3; ++channel)
			delta += std::abs(int(pixel[channel]) - int(before[channel]));
		strongest = std::max(strongest, delta);
	}
	return strongest;
}

void verify_synthetic_ownership(preview& view) {
	auto& camera = view.state.map_state;
	const auto old_green = view.data.catalog.countries[2].color;
	const auto red = view.data.catalog.countries[1].color;
	view.set_country_color(2, red);
	view.selected = 0;
	camera.pos = {43.f / 129.f, .25f};
	camera.zoom = .3f; // Internal vector strokes are faded out at this scale.
	const auto center = view.screen(camera.pos.x, camera.pos.y);
	const auto international = ownership_stroke(view, center, false, 0);
	const auto update = view.set_province_ownership(2, 1, 1);
	const auto internal = ownership_stroke(view, center, false, 0);
	if(international < 15 || internal != 0 || update.tiles != 1 || !update.segments ||
			view.pick(center.x - 3, center.y) != 1 || view.pick(center.x + 3, center.y) != 2)
		throw std::runtime_error("Synthetic ownership failed to reclassify the vector boundary");
	view.set_country_color(1, rgb(40, 122, 206));
	view.draw();
	view.check(.22f, .25f, 1);
	view.check(.40f, .25f, 2);
	view.set_country_color(1, red);
	view.set_province_ownership(2, 0, 0);
	if(view.data.catalog.owners[2] != 0)
		throw std::runtime_error("Synthetic ownership did not clear an owner");
	if(view.set_province_ownership(2, 0, 0).tiles)
		throw std::runtime_error("An unchanged ownership update queued border work");
	view.set_province_ownership(2, 2, 2);
	view.set_country_color(2, old_green);
	view.fit();
}

#ifdef MERCATOR_EU4_PREVIEW
void verify_vanilla_ownership(preview& view, imported_eu4 const& imported, std::filesystem::path const& output) {
	const auto& catalog = view.data.catalog;
	auto& camera = view.state.map_state;
	const auto compact = [&](unsigned id) { return imported.source_to_map.at(id); };
	const auto troyes = compact(4390), champagne = compact(186), auxerrois = compact(4392);
	const auto france = catalog.owners.at(champagne), burgundy = catalog.owners.at(auxerrois);
	if(catalog.owners.at(troyes) != france || catalog.countries.at(france).tag != "FRA" ||
			catalog.countries.at(burgundy).tag != "BUR" || catalog.controllers.at(troyes) != france)
		throw std::runtime_error("The vanilla Troyes ownership fixture changed");
	const auto france_count = catalog.countries[france].owned, burgundy_count = catalog.countries[burgundy].owned;

	auto settings = std::tie(view.perspective_view, view.raised_terrain, view.light_terrain, view.sites, view.markers,
		view.captions, view.show_rivers, view.animate_water, view.outlines, view.country, view.selected);
	const auto saved_settings = std::apply([](auto const&... value) { return std::make_tuple(value...); }, settings);
	const auto capture = GetEnvironmentVariableW(L"MERCATOR_OWNERSHIP_CAPTURE", nullptr, 0) > 1;
	std::ofstream stats;
	if(capture) {
		auto name = output;
		name.replace_filename(output.stem().wstring() + L"-ownership.tsv");
		stats.open(name);
		if(!stats) throw std::runtime_error("Cannot write ownership fixture report");
		stats << "view\tphase\tfrance_stroke_rgb\tburgundy_stroke_rgb\tfrance_highlight_rgb\tburgundy_highlight_rgb"
			"\tcpu_ms\tgpu_ms\n";
	}
	view.select_map_mode(preview_map_mode::political);
	view.terrain_mix = 0.f;
	view.selected = 0;
	view.perspective_view = false;
	view.raised_terrain = false;
	view.light_terrain = true;
	view.sites = view.markers = view.captions = false;
	view.show_rivers = false;
	view.animate_water = false;
	const glm::vec2 map_size(camera.map_data.size_x, camera.map_data.size_y);
	const glm::vec2 north{2871.5f, 554.f};
	const glm::vec2 south{2878.5f, 567.f};
	const auto screen = [&](glm::vec2 pixel) { const auto uv = pixel / map_size; return view.screen(uv.x, uv.y); };
	const auto expect_pick = [&](glm::vec2 pixel, uint16_t expected) {
		const auto p = screen(pixel);
		if(view.pick(p.x, p.y) != expected) throw std::runtime_error("Vanilla ownership fixture changed province picking");
	};
	const preview_frame_timer timer;
	for(const auto zoom : {3.f * map_size.y / view.height, preview_camera::closest_zoom}) {
		camera.zoom = zoom;
		camera.pos = glm::vec2(2874.5f, 561.f) / map_size;
		const bool fragment_path = view.camera_pose().pixels_per_texel >= 8.f;
		if(!fragment_path && view.camera_pose().pixels_per_texel > 4.f)
			throw std::runtime_error("Troyes vector fixture must run below the contour transition");
		const auto snapshot = [&](wchar_t const* phase, bool after) {
			const int france_stroke = ownership_stroke(view, screen(north), true, 0);
			const int burgundy_stroke = ownership_stroke(view, screen(south), true, 0);
			const int france_highlight = ownership_stroke(view, screen(north), true, france);
			const int burgundy_highlight = ownership_stroke(view, screen(south), true, france);
			// EU4 draws no outline around a selected country, whichever way Troyes changes hands.
			(void)after;
			if(france_highlight > 4 || burgundy_highlight > 4)
				throw std::runtime_error("Selecting a country outlined its border at the Province of Troyes: " +
					std::to_string(france_highlight) + "/" + std::to_string(burgundy_highlight));
			expect_pick(north - glm::vec2(0.f, .7f), champagne);
			expect_pick(north + glm::vec2(0.f, .7f), troyes);
			expect_pick(south - glm::vec2(0.f, .7f), troyes);
			expect_pick(south + glm::vec2(0.f, .7f), auxerrois);
			view.country = 0;
			view.draw();
			const auto fill = ownership_sample(view, screen({2873.5f, 562.5f}));
			if(capture) {
				const auto [cpu, gpu] = timer.measure(view);
				auto picture = output;
				picture.replace_filename(output.stem().wstring() + (fragment_path ? L"-ownership-close-" : L"-ownership-vector-") + phase + L".bmp");
				view.capture(picture);
				view.country = france;
				view.draw();
				picture.replace_filename(picture.stem().wstring() + L"-selected.bmp");
				view.capture(picture);
				view.country = 0;
				view.draw();
				stats << (fragment_path ? "close" : "vector") << '\t' << (after ? "after" : "before") << '\t'
					<< france_stroke << '\t' << burgundy_stroke << '\t' << france_highlight << '\t' << burgundy_highlight
					<< '\t' << cpu << '\t' << gpu << '\n';
			}
			return std::tuple{fill, france_stroke, burgundy_stroke};
		};
		const auto [before, france_internal, burgundy_international] = snapshot(L"before", false);
		const auto changed = view.set_province_ownership(troyes, burgundy, burgundy);
		if(changed.tiles != 1 || !changed.segments || catalog.countries[france].owned != france_count - 1 ||
				catalog.countries[burgundy].owned != burgundy_count + 1 ||
				catalog.political_colors[troyes] != catalog.countries[burgundy].color)
			throw std::runtime_error("Ownership transfer did not update the compact political snapshot");
		const auto [after, france_international, burgundy_internal] = snapshot(L"after", true);
		// Troyes (Champagne area) and Auxerrois (West Burgundy) are in different EU4 areas, so under one owner their edge
		// becomes a state border: it changes, but it is darker than the country border it replaces, not lighter.
		if(before == after || (!fragment_path && (france_international <= france_internal || burgundy_internal == burgundy_international)))
			throw std::runtime_error("Troyes fill or ordinary boundary styles did not update: " +
				std::to_string(france_internal) + "/" + std::to_string(france_international) + " " +
				std::to_string(burgundy_international) + "/" + std::to_string(burgundy_internal));
		const auto old_color = catalog.countries[burgundy].color;
		view.set_country_color(burgundy, rgb(42, 178, 140));
		view.draw();
		if(ownership_sample(view, screen({2873.5f, 562.5f})) == after)
			throw std::runtime_error("The transferred province did not receive its new owner's new color");
		view.set_country_color(burgundy, old_color);
		view.set_province_ownership(troyes, france, france);
		view.draw();
		if(ownership_sample(view, screen({2873.5f, 562.5f})) != before)
			throw std::runtime_error("Restoring original ownership retained a modified political fill");
	}

	const glm::vec2 troyes_center{2873.5f, 562.5f};
	const auto base_color = ownership_sample(view, screen(troyes_center));
	const auto sample_occupation = [&] {
		const auto center = screen(troyes_center);
		constexpr int size = 48;
		std::array<uint8_t, size * size * 4> pixels{};
		glReadPixels(center.x - size / 2, view.dock() + view.height - center.y - size / 2,
			size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		return pixels;
	};
	const auto plain = sample_occupation();
	const auto control = view.set_province_ownership(troyes, france, burgundy);
	view.draw();
	if(control.tiles || catalog.occupation_colors[troyes] != catalog.countries[burgundy].color ||
			sample_occupation() == plain)
		throw std::runtime_error("A controller change failed to draw occupation without rebuilding borders");
	// Rebels hold a province as the REB country (common/countries/Rebels.txt, colour 30 30 30): its stripes too.
	if(catalog.rebel_country && catalog.rebel_country < catalog.countries.size()) {
		view.set_province_ownership(troyes, france, catalog.rebel_country);
		view.draw();
		if(!catalog.occupation_colors[troyes] || catalog.occupation_colors[troyes] != catalog.countries[catalog.rebel_country].color ||
				sample_occupation() == plain)
			throw std::runtime_error("A rebel-held province drew no occupation stripes");
	}
	view.set_province_ownership(troyes, france, france);
	view.set_province_ownership(troyes, 0, 0);
	view.draw();
	if((catalog.political_colors[troyes] >> 24) || ownership_sample(view, screen(troyes_center)) == base_color)
		throw std::runtime_error("Unowned land retained a political fill");
	expect_pick(troyes_center, troyes);
	view.set_province_ownership(troyes, france, france);

	view.captions = true;
	view.fit();
	view.draw();
	const auto generation = view.labels.layout_generation();
	const auto france_territory = [&] {
		auto const& entry = catalog.countries[france];
		uint32_t area = 0;
		for(auto i = entry.first_path; i < entry.last_path; ++i) area += catalog.label_paths[i].land_texels;
		return area;
	};
	const auto france_label_area = france_territory();
	view.selected = troyes;
	const auto began = std::chrono::steady_clock::now();
	const auto update = view.set_province_ownership(troyes, burgundy, burgundy);
	const auto submit_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
	if(view.dirty_label_countries.empty() || !view.dirty_label_countries[france] || !view.dirty_label_countries[burgundy])
		throw std::runtime_error("A territory update did not invalidate both country routes");
	wchar_t description[1024]{};
	GetWindowTextW(view.panel, description, int(std::size(description)));
	if(std::wstring_view(description).find(catalog.countries[burgundy].label) == std::wstring_view::npos)
		throw std::runtime_error("The selected province panel retained its old owner");
	view.selected = 0;
	const auto label_began = std::chrono::steady_clock::now();
	view.draw();
	const auto label_draw_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - label_began).count();
	if(view.labels.layout_generation() <= generation || !view.dirty_label_countries.empty() ||
			france_territory() >= france_label_area)
		throw std::runtime_error("Country label routes did not refresh at a stationary camera");
	const auto refreshed_generation = view.labels.layout_generation();
	view.draw();
	if(view.labels.layout_generation() != refreshed_generation)
		throw std::runtime_error("An unchanged view recalculated its label layout");
	view.set_province_ownership(troyes, france, france);
	view.draw();
	{
		// Province names: only the renamed province is laid out again, which must give what laying out every name gives.
		const auto overview = camera.zoom;
		camera.zoom = 43.f;
		view.draw();
		view.set_province_ownership(troyes, burgundy, burgundy);
		const auto names_began = std::chrono::steady_clock::now();
		view.draw();
		const auto renamed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - names_began).count();
		const std::vector<preview_label_ink> ink(view.labels.province_ink().begin(), view.labels.province_ink().end());
		const std::vector<glm::vec4> uv(view.labels.province_ink_uv().begin(), view.labels.province_ink_uv().end());
		view.labels.invalidate_province_names();
		const auto full_began = std::chrono::steady_clock::now();
		view.draw();
		if(capture) stats << "# renamed_province_draw_ms=" << renamed_ms << "\tall_province_names_draw_ms="
			<< std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - full_began).count() << '\n';
		const auto full_ink = view.labels.province_ink();
		const auto full_uv = view.labels.province_ink_uv();
		if(ink.size() != full_ink.size() || uv.size() != full_uv.size() ||
				(!ink.empty() && (std::memcmp(ink.data(), full_ink.data(), full_ink.size_bytes()) ||
				std::memcmp(uv.data(), full_uv.data(), full_uv.size_bytes()))))
			throw std::runtime_error("A renamed province's name differs from a full layout of the province names");
		if(ink.empty() && view.labels.uses_installed_font()) throw std::runtime_error("No province name was laid out close to the map");
		view.set_province_ownership(troyes, france, france);
		camera.zoom = overview;
		view.draw();
	}
	settings = saved_settings;
	view.update_label();
	if(capture) stats << "# tiles=" << update.tiles << "\tsegments=" << update.segments
		<< "\tland_index_bytes=" << view.boundaries.land_index_bytes() << "\ttransfer_submit_us=" << submit_us
		<< "\tfirst_label_draw_ms=" << label_draw_ms << '\n';
}
#endif

LRESULT preview_proc_body(preview* view, HWND hwnd, UINT message, WPARAM key, LPARAM value);
// Messages that can carry a player's command (clicks, keys, menu and control commands) run as transactions between
// two days of the simulation thread (preview::sim_transaction). The rest only move the camera, hover or lay out the
// view, which reads the interface's snapshot, so they never wait for a day.
inline bool preview_command_message(UINT message) {
	switch(message) {
	case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
	case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
	case WM_MBUTTONDOWN: case WM_MBUTTONUP:
	case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_CHAR:
	case WM_COMMAND: case WM_CONTEXTMENU: case WM_HSCROLL: case WM_VSCROLL: case WM_NOTIFY:
		return true;
	default:
		return false;
	}
}
LRESULT CALLBACK preview_proc(HWND hwnd, UINT message, WPARAM key, LPARAM value) {
	if(message == WM_NCCREATE) {
		auto const* create = reinterpret_cast<CREATESTRUCTW*>(value);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
	}
	auto* view = reinterpret_cast<preview*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	if(!view) return DefWindowProcW(hwnd, message, key, value);
	if(!view->in_sim_transaction && preview_command_message(message)) { // counted as a command with or without the thread
		LRESULT result = 0;
		view->sim_transaction([&] { result = preview_proc_body(view, hwnd, message, key, value); });
		return result;
	}
	return preview_proc_body(view, hwnd, message, key, value);
}
LRESULT preview_proc_body(preview* view, HWND hwnd, UINT message, WPARAM key, LPARAM value) {
	const int x = GET_X_LPARAM(value), y = GET_Y_LPARAM(value);
	switch(message) {
	case WM_SIZE:
		if(key != SIZE_MINIMIZED) view->resize(LOWORD(value), HIWORD(value));
		return 0;
	case WM_DPICHANGED: {
		const auto& placement = *reinterpret_cast<RECT const*>(value);
		view->set_dpi(HIWORD(key));
		SetWindowPos(hwnd, nullptr, placement.left, placement.top, placement.right - placement.left,
			placement.bottom - placement.top, SWP_NOZORDER | SWP_NOACTIVATE);
		return 0;
	}
	case WM_GETMINMAXINFO: {
		auto& limits = *reinterpret_cast<MINMAXINFO*>(value);
		limits.ptMinTrackSize = {view->controls.scale(650), view->controls.scale(420)};
		return 0;
	}
	case WM_COMMAND:
		switch(LOWORD(key)) {
		case country_combo:
			if(HIWORD(key) == CBN_SELCHANGE) {
				const auto row = SendMessageW(view->controls.combo, CB_GETCURSEL, 0, 0);
				if(row != CB_ERR) {
					const auto id = SendMessageW(view->controls.combo, CB_GETITEMDATA, WPARAM(row), 0);
					if(id != CB_ERR) view->choose_country(static_cast<unsigned>(id));
				}
			}
			return 0;
		case use_owner: view->choose_country(view->data.catalog.owners.at(view->selected)); SetFocus(hwnd); return 0;
		case fit_map: view->fit(); SetFocus(hwnd); return 0;
		case fullscreen_map: view->toggle_fullscreen(); SetFocus(hwnd); return 0;
		case toggle_sites:
			view->sites = SendMessageW(view->controls.sites, BM_GETCHECK, 0, 0) == BST_CHECKED;
			view->update_label();
			SetFocus(hwnd);
			return 0;
		case toggle_map_mode: view->switch_map_mode(); SetFocus(hwnd); return 0;
		case country_details: view->toggle_country_panel(); SetFocus(hwnd); return 0;
		case toggle_clock: view->use_calendar(); SetFocus(hwnd); return 0;
		case slower_clock: view->change_speed(-1); SetFocus(hwnd); return 0;
		case faster_clock: view->change_speed(1); SetFocus(hwnd); return 0;
		case save_preview: view->save_preview_state(); SetFocus(hwnd); return 0;
		case load_preview: view->load_preview_state(); SetFocus(hwnd); return 0;
		case show_capitals:
			view->markers = SendMessageW(view->controls.markers, BM_GETCHECK, 0, 0) == BST_CHECKED;
			SetFocus(hwnd);
			return 0;
		}
		break;
	case WM_CLOSE: view->exit = true; return 0;
	case WM_LBUTTONDOWN:
		if(preview_ui_trace()) {
			const auto hit = view->frontend.hit(x, y);
			std::fprintf(stderr, "ui press x=%d y=%d covered=%d hit=%u argument=%u\n", x, y, int(view->frontend.covers(x, y)),
				unsigned(hit.action), unsigned(hit.argument));
		}
		if(!view->frontend.covers(x, y)) {
			view->box_start = POINT{x, y};
			view->box_end = {x, y};
			view->boxing = false;
			SetCapture(hwnd);
			return 0;
		}
		if(view->frontend.covers(x, y)) {
			view->frontend.pressed = view->frontend.hit(x, y);
			view->frontend.tracking_press = true;
			view->frontend.invalidate();
			SetCapture(hwnd);
			if(view->frontend.pressed.action == preview_ui_action::minimap)
				if(auto position = view->frontend.minimap_position(x, y)) view->state.map_state.pos = *position;
			return 0;
		}
		break;
	case WM_LBUTTONUP:
		// messagelog_window's filter checkboxes, under any other control at the point.
		if(view->frontend.hit(x, y).action == preview_ui_action::none && view->frontend.message_log_click(x, y)) {
			view->frontend.tracking_press = false;
			view->frontend.pressed = {};
			ReleaseCapture();
			view->frontend.invalidate();
			return 0;
		}
		if(preview_ui_trace()) {
			const auto hit = view->frontend.hit(x, y);
			std::fprintf(stderr, "ui release x=%d y=%d covered=%d hit=%u argument=%u\n", x, y, int(view->frontend.covers(x, y)),
				unsigned(hit.action), unsigned(hit.argument));
		}
		if(view->frontend.tracking_press) {
			view->frontend.tracking_press = false;
			view->frontend.invalidate();
			const auto hit = view->frontend.hit(x, y);
			if(hit == view->frontend.pressed && view->frontend.point(hit)) {
				view->play_click(hit);
				view->activate_ui(hit);
			}
			ReleaseCapture();
		} else if(view->box_start) {
			const auto pressed_at = *view->box_start;
			const bool boxed = view->boxing;
			view->box_start.reset();
			view->boxing = false;
			ReleaseCapture();
			if(boxed) view->select_box(pressed_at, {x, y});
			else view->select(pressed_at.x, pressed_at.y);
		} else if(!view->frontend.covers(x, y)) view->select(x, y);
		SetFocus(hwnd);
		return 0;
	case WM_RBUTTONUP:
		// A right-click on an alert dismisses it, Shift+right-click disables it (FUN_140e02120).
		if(const auto hit = view->frontend.hit(x, y); hit.action == preview_ui_action::alert) {
			view->frontend.dismiss_alert(hit.argument, (key & MK_SHIFT) != 0);
			view->frontend.hover({});
			view->frontend.invalidate();
			return 0;
		}
		// A right-click on a primary map mode slot opens its list (MAPMODE_RIGHTCLICK).
		if(const auto hit = view->frontend.hit(x, y); hit.action == preview_ui_action::map_mode_slot) {
			view->frontend.open_mapmode_list(0x20, hit.argument);
			view->frontend.invalidate();
			return 0;
		}
		if(!view->frontend.covers(x, y) && view->order_selected_army(x, y)) return 0;
		break;
	case WM_MBUTTONDOWN:
		if(view->frontend.covers(x, y) || view->frontend.in_main_menu()) return 0;
		view->dragging = true;
		view->last = {x, y};
		if(view->perspective_view) view->drag_anchor = view->map_under_cursor(x, y);
		SetCapture(hwnd);
		return 0;
	case WM_MBUTTONUP:
	case WM_CAPTURECHANGED:
		if(message == WM_CAPTURECHANGED && view->box_start) { view->box_start.reset(); view->boxing = false; }
		view->frontend.tracking_press = false;
		view->dragging = false;
		view->drag_anchor.reset();
		if(message == WM_MBUTTONUP) ReleaseCapture();
		return 0;
	case WM_MOUSELEAVE:
		view->frontend.hover({});
		return 0;
	case WM_MOUSEMOVE:
		if(view->box_start) {
			view->box_end = {x, y};
			// A press that moves more than a few pixels becomes a selection box (only while playing).
			if(!view->boxing && view->frontend.playing_country() &&
					std::max(std::abs(x - view->box_start->x), std::abs(y - view->box_start->y)) > view->controls.scale(5))
				view->boxing = true;
			return 0;
		}
		if(view->frontend.tracking_press && view->frontend.pressed.action == preview_ui_action::minimap) {
			if(auto position = view->frontend.minimap_position(x, y)) view->state.map_state.pos = *position;
			return 0;
		}
		if(view->frontend.active && !view->dragging) {
			TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
			TrackMouseEvent(&tracking);
			view->frontend.hover(view->frontend.hit(x, y));
		}
		if(view->dragging) {
			if(view->drag_anchor) view->pin_anchor(*view->drag_anchor, {
				std::clamp(x, 0, view->width - 1) + .5f, std::clamp(y, 0, view->height - 1) + .5f});
			else view->pan(float(view->last.x - x) / view->height, float(view->last.y - y) / view->height);
			view->last = {x, y};
		}
		return 0;
	case WM_MOUSEWHEEL: {
		POINT cursor{x, y};
		ScreenToClient(hwnd, &cursor);
		if(view->frontend.covers(cursor.x, cursor.y)) {
			view->frontend.scroll(GET_WHEEL_DELTA_WPARAM(key), cursor.x, cursor.y);
			return 0;
		}
		if(view->frontend.in_main_menu()) return 0; // EU4's menu camera is fixed
		view->zoom_smoothly(std::pow(1.18f, float(GET_WHEEL_DELTA_WPARAM(key)) / WHEEL_DELTA), cursor.x, cursor.y);
		return 0;
	}
	case WM_CONTEXTMENU: {
		POINT cursor{x, y};
		ScreenToClient(hwnd, &cursor);
		if(x != -1 && y != -1 && view->frontend.covers(cursor.x, cursor.y)) return 0;
		if(view->frontend.in_main_menu()) return 0;
		// In a campaign, right-clicking a country's land opens its diplomacy view, as in EU4.
		if(x != -1 && y != -1 && view->open_diplomacy_at(cursor.x, cursor.y)) return 0;
		// Elsewhere (water, unowned land) EU4 does nothing; the diagnostic map-mode list is only for Mercator's own window.
		if(!view->frontend.active) view->choose_map_mode();
		return 0;
	}
	case WM_CHAR:
		// The new colonial nation's name (NewColonialCountryPopup Line2) takes typed characters while the popup is open.
		if(view->frontend.colonial_popup_open()) {
			const auto c = wchar_t(key);
			if(c >= L' ' && c != 0x7f && view->frontend.colonial_name_edit.size() < 64) {
				view->frontend.colonial_name_edit += c;
				view->frontend.invalidate();
			}
			return 0;
		}
		break;
	case WM_KEYDOWN:
		// While NewColonialCountryPopup is open, keys edit its name: Backspace deletes, Enter (its AgreeButton's RETURN) and
		// Escape confirm; other keys do nothing, so typing does not pan the map or pause.
		if(view->frontend.colonial_popup_open()) {
			if(key == VK_BACK && !view->frontend.colonial_name_edit.empty()) { view->frontend.colonial_name_edit.pop_back(); view->frontend.invalidate(); }
			else if(key == VK_RETURN || key == VK_ESCAPE) view->activate_ui({preview_ui_action::colonial_ok});
			return 0;
		}
		// The declare war dialog's DeclineButton answers ESCAPE (extra_shortcut).
		if(view->frontend.declare_war_target && key == VK_ESCAPE) {
			view->activate_ui({preview_ui_action::declare_war_cancel});
			return 0;
		}
		// The issue list's Back and the parliament window's close_button answer ESCAPE (parliament.gui).
		if(view->frontend.parliament_open && key == VK_ESCAPE) {
			view->activate_ui({view->frontend.parliament_choosing ? preview_ui_action::parliament_back : preview_ui_action::parliament_close});
			return 0;
		}
		// The war overview's close button answers ESCAPE.
		if(view->frontend.war_overview_enemy && key == VK_ESCAPE) {
			view->activate_ui({preview_ui_action::war_overview_close});
			return 0;
		}
		// The great powers window's close_button answers ESCAPE.
		if(view->frontend.great_powers_open && key == VK_ESCAPE) {
			view->activate_ui({preview_ui_action::great_powers_close});
			return 0;
		}
		// MessageSettingWindow's OK answers RETURN and its Cancel ESCAPE; DefaultPopup's CenterOK answers RETURN.
		if(view->frontend.message_popup_shown && !view->frontend.message_settings_type.empty() && (key == VK_RETURN || key == VK_ESCAPE)) {
			view->activate_ui({key == VK_RETURN ? preview_ui_action::message_settings_ok : preview_ui_action::message_settings_cancel});
			return 0;
		}
		if(view->frontend.message_popup_shown && key == VK_RETURN) {
			view->activate_ui({preview_ui_action::message_popup_ok});
			return 0;
		}
		// EU4's main menu answers only its own buttons: no panning, zooming, map modes or debug keys.
		if(view->frontend.in_main_menu() && key != VK_ESCAPE && key != VK_TAB && key != VK_RETURN && key != VK_F11) return 0;
		switch(key) {
		case VK_ESCAPE:
			if(view->frontend.visible_management() != preview_management_page::inspector)
				view->frontend.open_management(preview_management_page::inspector);
			else if(view->frontend.province_open()) view->activate_ui({preview_ui_action::close});
			else if(view->frontend.playing_country() && (view->selected_army >= 0 || !view->selected_armies.empty() || view->frontend.selected_army >= 0))
				view->activate_ui({preview_ui_action::army_close}); // the army window (and selection) goes before the menu
			else if(view->frontend.playing_country()) {
				// In a campaign Escape only works the windows: with none left open it shows or hides the in-game menu (as
				// EU4 does). Leaving the country is the menu's Exit, never Escape itself.
				auto const& layouts = view->data.catalog.interface_layouts;
				if(const auto layout = layouts.find("mercator_campaign"); layout != layouts.end())
					if(const auto menu = layout->second.find(0, "ingame_menu")) { view->frontend.toggle_widget(menu); InvalidateRect(hwnd, nullptr, FALSE); }
			}
			else if(view->frontend.active && !view->frontend.in_main_menu() && view->frontend.point({preview_ui_action::main_menu}))
				view->activate_ui({preview_ui_action::main_menu}); // EU4's lobby: Escape is Back
			else view->exit = true;
			break;
		case VK_TAB: if(view->frontend.active) view->frontend.cycle_focus(GetKeyState(VK_SHIFT) < 0); break;
		case VK_RETURN: if(view->frontend.active) view->activate_ui(view->frontend.focused_action()); break;
		case VK_HOME: if(!view->frontend.in_main_menu()) view->fit(); break;
		case VK_F11: view->toggle_fullscreen(); break;
		case VK_F2: view->choose_map_mode(); break;
		case VK_LEFT: view->pan(-.05f, 0); break;
		case VK_RIGHT: view->pan(.05f, 0); break;
		case VK_UP: view->pan(0, -.05f); break;
		case VK_DOWN: view->pan(0, .05f); break;
		case VK_SPACE:
			if(key && (value & (LPARAM(1) << 30))) break;
			if(view->frontend.active && !view->frontend.playing_country()) break; // EU4's menu and lobby keep time still
			if(view->data.synthetic) { advance_module_day(view->state); view->update_label(); }
			else view->use_calendar();
			break;
		case VK_OEM_MINUS: case VK_SUBTRACT: if(!view->data.synthetic && (!view->frontend.active || view->frontend.playing_country())) view->change_speed(-1); break;
		case VK_OEM_PLUS: case VK_ADD: if(!view->data.synthetic && (!view->frontend.active || view->frontend.playing_country())) view->change_speed(1); break;
		case 'B': view->outlines = !view->outlines; break;
		case 'I': view->toggle_country_panel(); break;
		case 'G': view->raised_terrain = !view->raised_terrain; break;
		case 'P': if(!view->data.synthetic) view->toggle_camera(); break;
		case 'R': view->show_rivers = !view->show_rivers; break;
		case 'O':
			if(!view->data.synthetic) { view->show_models = !view->show_models; view->update_label(); }
			break;
		case 'V': view->show_vegetation = !view->show_vegetation; break;
		case 'N': if(view->captions_loaded) view->captions = !view->captions; break;
		case 'M': view->switch_map_mode(); break;
		case 'S': if(view->data.synthetic) view->remember(); else view->save_preview_state(); break;
		case 'L': if(view->data.synthetic) view->restore(); else view->load_preview_state(); break;
		}
		return 0;
	}
	return DefWindowProcW(hwnd, message, key, value);
}
}

int run_world_preview(sys::state& state, int argc, wchar_t** argv) {
	preview_sampler::install_crash_report();
	const auto command = std::wstring_view(argv[1]);
	const bool parity = command == L"--eu4-map-parity";
	const bool modded = command == L"--eu4-map-mod";
	const bool frontend_ui = command == L"--eu4-map-ui";
	const bool layered = modded || (frontend_ui && argc > 4 && std::wstring_view(argv[4]) == L"--layer");
	const bool eu4 = parity || modded || frontend_ui || command == L"--eu4-map";
	wchar_t overhead_setting[2]{};
	const bool overhead = GetEnvironmentVariableW(L"MERCATOR_CAMERA_ORTHO", overhead_setting, 2) == 1 && overhead_setting[0] == L'1';
	const int normal_args = eu4 ? 4 : 3;
	const bool verify = layered ? argc >= 8 && (argc - 4) % 3 == 1 : argc == normal_args + 1;
	const std::filesystem::path output = verify ? argv[argc - 1] : L"";
	// Project Alice's original fonts for text the installed EU4 fonts cannot draw (see original_fonts_win.hpp).
	register_original_fonts(argc > 2 ? std::filesystem::path(argv[2]) : std::filesystem::path{});
	auto report = output;
	report += L".txt";
#ifdef MERCATOR_EU4_PREVIEW
	std::filesystem::path water_output;
	std::ofstream mod_trace;
	const auto trace = [&](std::string_view phase) { if(mod_trace.is_open()) mod_trace << phase << std::endl; };
#endif
	try {
#ifdef MERCATOR_EU4_PREVIEW
		if(eu4 && !modded && !verify) {
			wchar_t* requested = nullptr;
			size_t count = 0;
			if(_wdupenv_s(&requested, &count, L"MERCATOR_WATER_CAPTURE") == 0 && requested) {
				std::unique_ptr<wchar_t, decltype(&std::free)> path(requested, std::free);
				water_output = path.get();
			}
		}
#endif
		if(layered ? (argc < 7 || (!verify && (argc - 4) % 3 != 0))
				: ((argc != normal_args && !verify) || (parity && !verify)))
			throw std::runtime_error("Usage: Mercator.exe --synthetic-map ASSET_ROOT [CAPTURE.bmp], "
				"--eu4-map ASSET_ROOT EU4_ROOT [CAPTURE.bmp], --eu4-map-ui ASSET_ROOT EU4_ROOT [CAPTURE.bmp], "
				"--eu4-map-parity ASSET_ROOT EU4_ROOT OUTPUT_DIRECTORY, "
				"or --eu4-map-mod ASSET_ROOT EU4_ROOT --layer DESCRIPTOR PAYLOAD [--layer DESCRIPTOR PAYLOAD ...] [CAPTURE.bmp]");
		const auto began = std::chrono::steady_clock::now();
		preview_data data;
		data.synthetic = !eu4;
#ifdef MERCATOR_EU4_PREVIEW
		std::unique_ptr<imported_eu4> imported;
		if(eu4) {
			if(modded && verify && GetEnvironmentVariableW(L"MERCATOR_MOD_TRACE", nullptr, 0)) {
				auto path = output;
				path += L".trace.txt";
				mod_trace.open(path);
				if(!mod_trace) throw std::runtime_error("Cannot open mod preview trace");
			}
			trace("mod layers");
			std::vector<mercator::eu4::Mod> layers;
			if(layered) for(int i = 4; i < argc - int(verify); i += 3) {
				if(std::wstring_view(argv[i]) != L"--layer") throw std::runtime_error("Expected --layer DESCRIPTOR PAYLOAD");
				layers.push_back(mercator::eu4::read_mounted_mod(argv[i + 1], argv[i + 2]));
			}
			imported = import_eu4(state, argv[3], data.colors, data.info, data.catalog, std::move(layers),
				mod_trace.is_open() ? &mod_trace : nullptr, frontend_ui);
			trace("preview window");
		}
#else
		if(eu4) throw std::runtime_error("This build has no pinned EU4 SDK");
#endif
		if(!eu4) {
			const game_module fixture{"synthetic-map", start, end, load_fixture, nullptr, &data};
			if(!start_module(state, fixture)) throw std::runtime_error("Synthetic scenario initialization failed");
		}
		const auto world_ready = std::chrono::steady_clock::now();
		simple_fs::add_root(state.common_fs, argv[2]);

		preview view{state, data};
		view.frontend.active = frontend_ui;
#ifdef MERCATOR_EU4_PREVIEW
		// The new campaign's start (the history effects, start armies, statics, trade ...), run once before the first day; the
		// windowed start and MERCATOR_HEADLESS both call it.
		const auto campaign_start_setup = [&] {
			// The start's reform check (reforms whose potential fails are dropped), before anything runs.
			preview_assign_unknown_goods(data.catalog, 1444u); // provinces with history trade_goods = unknown
			preview_run_history_effects(data.catalog); // add_prestige, change_estate_land_share, if blocks ... from country history
			// The start armies again, from the force limits after the country history effects and before the province triggered
			// modifiers: Ming's Domination autonomy (25 / 10 / 50 by region) takes its limit from 126 to 100, and the 1444 save
			// has 74 regiments, not 94; Aragon's 1443 catalonia_area autonomy gives the saves' 19, not 21. The obsidian sources'
			// +1 (MAY_obsidian_source) does not count: KAQ 4, KIC 5 and OTO 5 as in the 1445 save.
			preview_aggregate_economy(data.catalog);
			{
				// generate_preview_armies also sets the start prestige (+-5), treasury and monarch power; keep what the history
				// effects gave (Ming's add_prestige = 45: 50 in both saves).
				struct kept { double prestige, treasury; std::array<double, 3> power; };
				std::vector<kept> before;
				for(auto const& k : data.catalog.countries) before.push_back({k.prestige, k.military.treasury, {k.military.power[0], k.military.power[1], k.military.power[2]}});
				generate_preview_armies(data.catalog);
				// MERCATOR_START_ARMY_DUMP=<file>: each start army's owner, province (history id) and regiment count, to compare
				// with a 1444 save's armies.
				if(char army_path[512] = {}; GetEnvironmentVariableA("MERCATOR_START_ARMY_DUMP", army_path, sizeof(army_path))) {
					std::ofstream out(army_path);
					for(auto const& a : data.catalog.armies)
						if(!a.navy && a.owner < data.catalog.countries.size() && a.location < data.catalog.province_profiles.size())
							out << data.catalog.countries[a.owner].tag << ' ' << data.catalog.province_profiles[a.location].original_id << ' ' << a.units.size() << '\n';
				}
				data.catalog.start_armies_raised = true; // trading bonuses apply from here (preview_aggregate_economy)
				for(size_t i = 0; i < before.size() && i < data.catalog.countries.size(); ++i) {
					auto& k = data.catalog.countries[i];
					k.prestige = before[i].prestige; k.military.treasury = before[i].treasury;
					for(size_t s = 0; s < 3; ++s) k.military.power[s] = before[i].power[s];
				}
				// +2 prestige for each accepted culture the history adds (inferred from the 1444 save, two days in: of the
				// countries whose history adds one, 52 of 53 start at +2 over the +-5, and 11 of 13 with two at +4, Toulouse's
				// add_accepted_culture of its own primary culture included; the effect's engine code is not traced).
				for(auto& k : data.catalog.countries) k.prestige += 2.0 * k.history_accepted_cultures;
				// The setup's two month updates (FUN_140773b20 runs FUN_14075d690 twice; the country part FUN_1402f36c0) also
				// add monthly_splendor under Mandate of Heaven, as preview_splendor_month does: the 1444 save, two days in, holds
				// 2 for 646 countries (base_values 1, twice).
				for(int month = 0; month < 2; ++month) preview_splendor_month(data.catalog);
			}
			preview_triggered_modifiers_month(data.catalog); // province triggered modifiers in force at the start
			preview_start_union_rulers(data.catalog); // personal union juniors share the senior's ruler
			preview_start_validate_reforms(data.catalog);
			preview_sync_estate_modifiers(data.catalog);
			preview_apply_prestige_and_marriages(data.catalog); // the level-scaled statics (devotion, legitimacy ...) at the start
			preview_apply_level_modifiers(data.catalog);
			preview_aggregate_economy(data.catalog);
			preview_refresh_trade(data.catalog); // trade from the start's goods (import's was before the start adjustments)
			preview_ai_merchants(data.catalog, data.catalog.player, true); // the start's merchants, placed at once
			// Two tradition months before the first day: the 1444.11.13 save (two days in, no month tick yet) has every start
			// tradition two fixed-point steps down (5 -> 4.960, 11 -> 10.910) and the 1445.2.2 save five (4.900, 10.775).
			// eu4.exe's setup runs the per-country monthly update (FUN_1402f36c0) from FUN_14075d690; the count of two is read
			// from the saves (inferred), the step itself is traced (preview_tradition_month).
			for(auto& k : data.catalog.countries) if(k.owned) { preview_tradition_month(k); preview_tradition_month(k); }
			preview_aggregate_economy(data.catalog); // with the node powers the merchant republic bonus uses
		};
		const auto start_tag_campaign = [&](bool focus_capital) {
			// MERCATOR_START_TAG=<TAG>: start the campaign as that country, paused on the start date, as EU4's -start_tag does
			// (UI verification sessions, tools/eu4_ui/ui_session.ps1).
			if(char tag[16] = {}; GetEnvironmentVariableA("MERCATOR_START_TAG", tag, sizeof(tag))) {
				if(const auto found = data.catalog.tag_index.find(tag); found != data.catalog.tag_index.end() && found->second < data.catalog.countries.size()) {
					view.choose_country(found->second, focus_capital);
					view.activate_ui({preview_ui_action::campaign});
				} else std::fprintf(stderr, "MERCATOR_START_TAG: no country %s\n", tag);
			}
		};
		// MERCATOR_CLOCK_PROFILE's days at full speed (below), windowed or headless.
		const auto run_clock_days = [&](char const* days_text) {
			preview_clock_profile::on = true;
			preview_trigger_profile_on = std::getenv("MERCATOR_TRIGGER_PROFILE") != nullptr; // per-trigger self times (slows the run)
			const auto before = state.current_date;
			const auto wall = std::chrono::steady_clock::now();
			// CPU time of this thread: steadier than wall time while other programs load the machine.
			const auto thread_cpu_ms = [] {
				FILETIME created{}, exited{}, kernel{}, user{};
				GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user);
				const auto ms = [](FILETIME t) { return double((uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000.0; };
				return ms(kernel) + ms(user);
			};
			const double cpu_before = thread_cpu_ms();
			view.clock.set_speed(preview_clock::max_speed);
			view.clock.pause(false);
			// MERCATOR_YEAR_LOG=<file>: one line per game year (each 1 January) for long runs, to spot what runs away or stalls
			// and to compare a game's course with EU4's (tools/eu4_parity/compare_systems.py). Columns: year, wars active,
			// wars started that year, countries owned, alliances, total treasury, total development, land regiments, total
			// land force limit, countries over their force limit, decisions taken that year, non-finite treasuries, seconds.
			std::FILE* year_log = nullptr;
			if(char path[512] = {}; GetEnvironmentVariableA("MERCATOR_YEAR_LOG", path, sizeof(path))) {
				year_log = std::fopen(path, "w");
				if(year_log) std::fprintf(year_log, "year wars wars_started owned alliances treasury development regiments force_limit over_limit decisions bad_treasury seconds\n");
			}
			auto year_of = [&] { return (data.catalog.start_days + int(data.catalog.today)) / 365; };
			int logged_year = year_of();
			std::vector<char> held_land; // MERCATOR_WAR_LOG: who held land at the last year's end
			std::set<std::wstring> wars_seen;
			for(auto const& w : data.catalog.wars) wars_seen.insert(w.name);
			size_t wars_started = 0, decisions_before = data.catalog.decisions_taken.size();
			auto year_wall = std::chrono::steady_clock::now();
			auto write_year = [&](int year) {
				if(!year_log) return;
				auto const& cat = data.catalog;
				size_t owned = 0, alliances = 0, over = 0, bad = 0;
				double treasury = 0, force_limit = 0;
				std::vector<size_t> regiments(cat.countries.size());
				for(auto const& army : cat.armies) if(!army.navy && army.owner < regiments.size()) regiments[army.owner] += army.units.size();
				size_t regiment_total = 0;
				for(unsigned id = 1; id < cat.countries.size(); ++id) {
					auto const& k = cat.countries[id];
					if(!k.owned) continue;
					++owned;
					alliances += k.allies.size();
					if(!std::isfinite(k.military.treasury)) ++bad; else treasury += k.military.treasury;
					force_limit += k.economy.land_force_limit;
					regiment_total += regiments[id];
					if(double(regiments[id]) > k.economy.land_force_limit + 0.5) ++over;
				}
				// MERCATOR_LEDGER_LOG=<file>: each year, every country's income and expenses over the year just ended (the
				// ledger slots' change since the last line, as EU4's lastyearincome / lastyearexpense hold them), its treasury,
				// regiments and land force limit: "year TAG treasury regiments force_limit | <19 income> | <38 expense>".
				if(static std::FILE* ledger_log = [] { char p[520] = {}; return GetEnvironmentVariableA("MERCATOR_LEDGER_LOG", p, 512) ? std::fopen(p, "w") : nullptr; }(); ledger_log) {
					static std::vector<std::pair<std::array<double, 19>, std::array<double, 38>>> last;
					last.resize(cat.countries.size());
					for(unsigned id = 1; id < cat.countries.size(); ++id) {
						auto const& m = cat.countries[id].military;
						if(cat.countries[id].owned) {
							std::fprintf(ledger_log, "%d %s %.1f %zu %.1f |", year, cat.countries[id].tag.c_str(), m.treasury, regiments[id], cat.countries[id].economy.land_force_limit);
							for(size_t i = 0; i < m.income_book.size() && i < 19; ++i) std::fprintf(ledger_log, " %.2f", m.income_book[i] - last[id].first[i]);
							std::fprintf(ledger_log, " |");
							for(size_t i = 0; i < m.expense_book.size() && i < 38; ++i) std::fprintf(ledger_log, " %.2f", m.expense_book[i] - last[id].second[i]);
							std::fputc('\n', ledger_log);
						}
						for(size_t i = 0; i < m.income_book.size() && i < 19; ++i) last[id].first[i] = m.income_book[i];
						for(size_t i = 0; i < m.expense_book.size() && i < 38; ++i) last[id].second[i] = m.expense_book[i];
					}
					std::fflush(ledger_log);
				}
				// MERCATOR_CLAIM_DEBUG: countries by force limit less regiments (0 .. 5, 6 and more), against the saves' spread.
				if(static const bool gap_debug = std::getenv("MERCATOR_CLAIM_DEBUG") != nullptr; gap_debug) {
					size_t gaps[7] = {};
					for(unsigned id = 1; id < cat.countries.size(); ++id)
						if(cat.countries[id].owned)
							++gaps[size_t(std::clamp(cat.countries[id].economy.land_force_limit - double(regiments[id]), 0.0, 6.0))];
					std::fprintf(stderr, "gap %d %zu %zu %zu %zu %zu %zu %zu\n", year, gaps[0], gaps[1], gaps[2], gaps[3], gaps[4], gaps[5], gaps[6]);
				}
				int64_t development = 0;
				for(size_t p = 1; p < cat.owners.size() && p < cat.development.size(); ++p) if(cat.owners[p]) development += cat.development[p];
				// MERCATOR_WAR_LOG: the countries that held land a year ago and hold none now.
				if(std::FILE* log = preview_war_log()) {
					std::vector<char> holds(cat.countries.size(), 0);
					for(size_t p = 1; p < cat.owners.size(); ++p) if(cat.owners[p] && cat.owners[p] < holds.size()) holds[cat.owners[p]] = 1;
					if(held_land.size() == holds.size())
						for(size_t id = 1; id < holds.size(); ++id) if(held_land[id] && !holds[id]) std::fprintf(log, "gone %d %s\n", year, cat.countries[id].tag.c_str());
					held_land = std::move(holds);
					std::fflush(log);
				}
				const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - year_wall).count();
				std::fprintf(year_log, "%d %zu %zu %zu %zu %.1f %lld %zu %.1f %zu %zu %zu %.2f\n", year, cat.wars.size(), wars_started, owned, alliances / 2,
					treasury, (long long)development, regiment_total, force_limit, over, cat.decisions_taken.size() - decisions_before, bad, seconds);
				std::fflush(year_log);
				// <year log>.low: the country with the lowest treasury, with its cumulative income and expense books (the
				// ledger slots), to find what drains a treasury.
				if(static std::FILE* low = [&] { char p2[520] = {}; GetEnvironmentVariableA("MERCATOR_YEAR_LOG", p2, 512); return std::fopen((std::string(p2) + ".low").c_str(), "w"); }(); low) {
					unsigned worst = 0;
					for(unsigned id = 1; id < cat.countries.size(); ++id)
						if(cat.countries[id].owned && (!worst || cat.countries[id].military.treasury < cat.countries[worst].military.treasury)) worst = id;
					if(worst) {
						auto const& k = cat.countries[worst];
						std::fprintf(low, "%d %s %.1f |", year, k.tag.c_str(), k.military.treasury);
						for(const double v : k.military.income_book) std::fprintf(low, " %.1f", v);
						std::fprintf(low, " |");
						for(const double v : k.military.expense_book) std::fprintf(low, " %.1f", v);
						std::fputc(10, low);
						std::fflush(low);
					}
				}
				wars_started = 0;
				decisions_before = cat.decisions_taken.size();
				year_wall = std::chrono::steady_clock::now();
			};
			// MERCATOR_CAMPAIGN_ROUNDTRIP=<day>: capture the campaign (preview::capture_campaign) when the run reaches that many
			// days, finish the run, then replace the campaign with the capture (replace_campaign) and run the same days again.
			// Both ends print "campaign digest" (preview_campaign_digest); equal digests show the capture holds everything the
			// days depend on. The direct run's state dump goes to <MERCATOR_STATE_DUMP>.direct.
			const int roundtrip_day = [] { char t[16] = {}; return GetEnvironmentVariableA("MERCATOR_CAMPAIGN_ROUNDTRIP", t, sizeof(t)) ? std::atoi(t) : -1; }();
			std::optional<preview_campaign_capture> roundtrip;
			bool roundtrip_taken = false;
			const auto end_day = before.value + std::atoi(days_text);
			// One update_calendar can run several days at the maximum speed, so without a stop day a run sometimes ended a day
			// late (1101 of 1100 days in 2 of 6 runs, which looked like nondeterminism). The day loop stops at end_day exactly.
			view.sim_stop_day = int(end_day);
			const auto digest = [&] {
				std::array<std::mt19937, 8> dice;
				const auto streams = view.campaign_dice();
				for(size_t k = 0; k < dice.size(); ++k) dice[k] = *streams[k];
				return preview_campaign_digest(data.catalog, dice);
			};
			for(int pass = 0; pass < 2; ++pass) {
			if(pass == 1) {
				if(!roundtrip) break;
				std::fprintf(stderr, "campaign digest direct %016llx at day %u\n", (unsigned long long)digest(), unsigned(state.current_date.value));
				if(char state_path[512] = {}; GetEnvironmentVariableA("MERCATOR_STATE_DUMP", state_path, sizeof(state_path)))
					view.write_state_dump((std::string(state_path) + ".direct").c_str());
				const auto replaced = view.replace_campaign(std::move(*roundtrip));
				roundtrip.reset();
				if(!replaced.empty()) { std::fprintf(stderr, "campaign round trip: %s\n", replaced.c_str()); break; }
				std::fprintf(stderr, "campaign round trip: resumed at day %u\n", unsigned(state.current_date.value));
				view.clock.set_speed(preview_clock::max_speed);
				view.clock.pause(false);
			}
			while(state.current_date.value < end_day && view.clock.running) {
				if(roundtrip_day >= 0 && !roundtrip_taken && state.current_date.value >= before.value + unsigned(roundtrip_day)) {
					roundtrip = view.capture_campaign();
					roundtrip_taken = true;
					std::fprintf(stderr, "campaign round trip: captured at day %u (tick %llu)\n", unsigned(state.current_date.value), (unsigned long long)roundtrip->tick);
				}
				if(roundtrip_taken) std::fprintf(stderr, "campaign day %u %016llx\n", unsigned(state.current_date.value), (unsigned long long)digest());
				view.update_calendar(preview_clock::duration::zero());
				// The day's map updates (glTexSubImage2D on every owner or controller change) are queued in the driver and released
				// only once it is handed them: with no frames drawn here, flush them each day, or the queue grows ~100 MB a year.
				if(view.hwnd) glFlush(); // no queue without a window (MERCATOR_HEADLESS)
				if(!year_log) continue;
				for(auto const& w : data.catalog.wars) if(wars_seen.insert(w.name).second) ++wars_started;
				if(const int y = year_of(); y != logged_year) { write_year(y); logged_year = y; }
			}
			}
			if(roundtrip_taken) std::fprintf(stderr, "campaign digest replay %016llx at day %u\n", (unsigned long long)digest(), unsigned(state.current_date.value));
			if(year_log) std::fclose(year_log);
			const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wall).count();
			const double cpu_total = thread_cpu_ms() - cpu_before;
			std::vector<std::pair<double, std::string>> rows;
			for(auto const& [name, ms] : preview_clock_profile::ms) rows.emplace_back(ms, name);
			std::ranges::sort(rows, std::greater{});
			std::fprintf(stderr, "clock profile: %d days, %.0f ms wall, %.0f ms main-thread CPU\n", int(state.current_date.value - before.value), total, cpu_total);
			for(auto const& [ms, name] : rows) std::fprintf(stderr, "%10.1f ms  %s\n", ms, name.c_str());
			preview_clock_profile::on = false;
			preview_trigger_profile_on = false;
			// MERCATOR_STATE_DUMP=<file>: each country's state after the run (treasury, stability, prestige, flags, modifiers,
			// privileges, crown land, decisions taken), to check that a speed-up leaves the results unchanged.
			if(char state_path[512] = {}; GetEnvironmentVariableA("MERCATOR_STATE_DUMP", state_path, sizeof(state_path))) {
				view.write_state_dump(state_path);
			}
			// MERCATOR_MANPOWER_DUMP=<file>: each country's max manpower and max sailors after the run (tab-separated, with a
			// header, as the start economy dump), to compare caps after start events such as Bohemia's devastation.
			if(char mp_path[512] = {}; GetEnvironmentVariableA("MERCATOR_MANPOWER_DUMP", mp_path, sizeof(mp_path))) {
				std::ofstream out(mp_path);
				out << "tag\tmax_manpower\tmax_sailors\n";
				for(auto const& k : data.catalog.countries)
					if(k.owned) out << k.tag << '\t' << k.economy.max_manpower << '\t' << k.economy.max_sailors << '\n';
				// Then each owned province: "p <id> <owner> <men> <autonomy> <local_manpower_modifier> <culture> <cores>".
				auto const& c = data.catalog;
				for(size_t q = 1; q < c.owners.size() && q < c.province_profiles.size(); ++q) {
					const unsigned owner = c.owners[q];
					if(!owner || owner >= c.countries.size()) continue;
					auto const& pr = c.province_profiles[q];
					out << "p " << pr.original_id << ' ' << c.countries[owner].tag << ' ' << (q < c.province_manpower.size() ? c.province_manpower[q] : 0.0) << ' '
						<< pr.local_autonomy << ' ' << (q < c.province_local_manpower.size() ? c.province_local_manpower[q] : 0.0) << ' ' << pr.culture_key << ' ';
					for(const auto core : pr.core_countries) if(core < c.countries.size()) out << c.countries[core].tag << ',';
					out << '\n';
				}
			}
			std::vector<std::tuple<double, uint64_t, std::string>> keys;
			for(auto const& [key, entry] : preview_trigger_profile) keys.emplace_back(entry.first, entry.second, key);
			std::ranges::sort(keys, std::greater{});
			for(size_t i = 0; i < keys.size() && i < 40; ++i)
				std::fprintf(stderr, "trigger %10.1f ms %10llu calls  %s\n", std::get<0>(keys[i]), (unsigned long long)std::get<1>(keys[i]), std::get<2>(keys[i]).c_str());
		};
		const auto write_units_dump = [&] {
		// MERCATOR_UNITS_DUMP=<file>: every country's land regiments and ships (after MERCATOR_CLOCK_PROFILE's days), then its
		// infantry, cavalry and artillery regiments, military technology and chosen units, for comparing the AI's recruiting
		// and army mix with a save: "TAG regiments ships infantry cavalry artillery mil_tech <infantry> <cavalry> <artillery>".
		if(char units_path[512] = {}; GetEnvironmentVariableA("MERCATOR_UNITS_DUMP", units_path, sizeof(units_path))) {
			std::ofstream units(units_path);
			std::vector<std::array<size_t, 5>> count(data.catalog.countries.size(), {0, 0, 0, 0, 0});
			for(auto const& army : data.catalog.armies) {
				if(army.owner >= count.size()) continue;
				count[army.owner][army.navy ? 1 : 0] += army.units.size();
				if(!army.navy)
					for(auto const& u : army.units) {
						auto const& kind = data.catalog.unit_types[u.type].kind;
						++count[army.owner][kind == "cavalry" ? 3 : kind == "artillery" ? 4 : 2];
					}
			}
			for(size_t id = 1; id < data.catalog.countries.size(); ++id) {
				auto const& k = data.catalog.countries[id];
				if(!k.owned) continue;
				units << k.tag;
				for(const size_t n : count[id]) units << " " << n;
				units << " " << k.tech[2];
				for(size_t kind = 0; kind < 3; ++kind) units << " " << (k.unit_keys[kind].empty() ? "-" : k.unit_keys[kind]);
				units << "\n";
			}
		}
		};
		// MERCATOR_HEADLESS=1 (with --eu4-map-ui): the campaign without a window or OpenGL, for dedicated hosts and tools
		// (Harbor #229-#231). The same start as the windowed one (campaign_start_setup, MERCATOR_START_TAG without moving
		// the camera), then MERCATOR_CLOCK_PROFILE's days and its dumps; map updates are dropped (apply_ownership_views).
		if(GetEnvironmentVariableW(L"MERCATOR_HEADLESS", nullptr, 0) > 0) {
			if(!eu4 || !frontend_ui) throw std::runtime_error("MERCATOR_HEADLESS needs --eu4-map-ui");
			campaign_start_setup();
			start_tag_campaign(false);
			if(char days_text[16] = {}; GetEnvironmentVariableA("MERCATOR_CLOCK_PROFILE", days_text, sizeof(days_text))) run_clock_days(days_text);
			write_units_dump();
			return 0;
		}
#endif
		wchar_t refraction_setting[2]{};
		if(eu4 && GetEnvironmentVariableW(L"MERCATOR_WATER_REFRACTION", refraction_setting, 2) == 1) {
			view.refraction.source_shading = refraction_setting[0] == L'2';
			view.use_water_refraction = refraction_setting[0] == L'1' || view.refraction.source_shading;
		}
		wchar_t river_setting[2]{};
		const bool river_configured = GetEnvironmentVariableW(L"MERCATOR_RIVER_MATERIAL", river_setting, 2) == 1;
		view.use_river_material = eu4 && !modded && (river_configured ? river_setting[0] == L'1' : true);
		wchar_t river_gain[16]{};
		if(const auto length = GetEnvironmentVariableW(L"MERCATOR_RIVER_GAIN", river_gain, 16); length > 0 && length < 16)
			view.boundaries.river_material.gain = std::clamp(float(_wtof(river_gain)), .1f, 4.f);
		// Calibration overrides for the heightmap coast (water plane height code; line offset in texels).
		wchar_t coast_value[16]{};
		if(const auto length = GetEnvironmentVariableW(L"MERCATOR_COAST_LEVEL", coast_value, 16); length > 0 && length < 16)
			view.height_coast_level = std::clamp(float(_wtof(coast_value)), 80.f, 110.f);
		if(const auto length = GetEnvironmentVariableW(L"MERCATOR_COAST_OFFSET", coast_value, 16); length > 0 && length < 16)
			view.height_coast_offset = std::clamp(float(_wtof(coast_value)), -1.f, 2.f);
		if(const auto length = GetEnvironmentVariableW(L"MERCATOR_SHORE_INSET", coast_value, 16); length > 0 && length < 16)
			view.shore_inset = std::clamp(float(_wtof(coast_value)), 0.f, 1.f);
		if(const auto length = GetEnvironmentVariableW(L"MERCATOR_COAST_SPREAD", coast_value, 16); length > 0 && length < 16)
			view.height_coast_spread = std::clamp(float(_wtof(coast_value)), 0.f, 4.f);
		view.seamless_water_reflections = modded;
		view.overview_sea_borders = eu4 && !modded;
		wchar_t atlas_lod[2]{};
		view.terrain_source_lod = eu4 && !modded && GetEnvironmentVariableW(L"MERCATOR_TERRAIN_ATLAS_SOURCE_LOD", atlas_lod, 2) == 1 &&
			atlas_lod[0] == L'1';
		if(modded) view.water_clock_rate = preview_legacy_wave_clock_rate;
		view.study_water = parity && (GetEnvironmentVariableW(L"MERCATOR_WATER_STUDY", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"MERCATOR_WAVE_CLOCK_STUDY", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"MERCATOR_WATER_REFLECTION_STUDY", nullptr, 0) > 1);
		// EU4 grades every frame with restorescene.shader (seasonal HSV and colour balance by latitude, then
		// Levels 0.04-0.8). It is on by default for the installed map; MERCATOR_SCENE_RESTORE=0 turns it off.
		wchar_t restore_setting[2]{};
		const bool restore_configured = GetEnvironmentVariableW(L"MERCATOR_SCENE_RESTORE", restore_setting, 2) == 1;
		if(eu4 && (restore_configured ? restore_setting[0] == L'1' : (!verify || parity || frontend_ui)))
			view.restore_mode = preview_restore_mode::seasonal;
		if(eu4 && (!verify || parity || frontend_ui)) {
			const auto style = preview_water_style();
			if(parity) view.water.reflection_mip_limit = style.reflection_mip_limit;
			else view.water = style;
		}
		wchar_t* configured_data = nullptr;
		size_t configured_size = 0;
		if(eu4 && !modded && _wdupenv_s(&configured_data, &configured_size, L"MERCATOR_DATA_DIR") == 0 && configured_data) {
			std::unique_ptr<wchar_t, decltype(&std::free)> configured(configured_data, std::free);
			const std::filesystem::path folder(configured.get());
			std::error_code error;
			if(folder.is_absolute() && std::filesystem::is_directory(folder, error)) {
				view.preview_save = folder / L"world-preview.state";
				view.graphics_settings_path = folder / L"mercator_settings.txt";
			}
		}
		// Graphics settings: MERCATOR_DATA_DIR's mercator_settings.txt when set, else the user's settings folder.
		if(view.graphics_settings_path.empty())
			view.graphics_settings_path = std::filesystem::path(simple_fs::get_full_name(simple_fs::get_or_create_settings_directory())) / L"mercator_settings.txt";
		view.graphics = preview_read_graphics_settings(view.graphics_settings_path);
		// The player's saved message settings replace messagetypes.txt's for their types.
		for(auto const& [type, flags] : view.graphics.messages)
			if(const auto found = data.catalog.message_types.find(type); found != data.catalog.message_types.end()) {
				auto& t = found->second;
				t.log = flags[0]; t.popup = flags[1]; t.onmap = flags[2]; t.pause = flags[3]; t.map_icon = flags[4];
			}
		preview_apply_graphics_override(view.graphics, std::getenv("MERCATOR_MODEL_SHADOWS"));
		view.frontend.shadows_on = view.graphics.shadows;
		state.win_ptr = std::make_unique<window::window_data_impl>();
		WNDCLASSW cls{};
		cls.style = CS_OWNDC;
		cls.lpfnWndProc = preview_proc;
		cls.hInstance = GetModuleHandleW(nullptr);
		cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		// EU4's own pointer: eu4.exe loads gfx/cursors/normal.cur (the "/cursors/normal.cur" path among its cursor table) as
		// the ordinary map and interface cursor. Taken through the mod overlay, so a mod's cursor replaces it.
		if(eu4 && data.catalog.asset) {
			const auto cursor_file = data.catalog.asset(L"gfx/cursors/normal.cur");
			std::error_code cursor_error;
			if(!cursor_file.empty() && std::filesystem::is_regular_file(cursor_file, cursor_error))
				if(const auto cursor = static_cast<HCURSOR>(LoadImageW(nullptr, cursor_file.c_str(), IMAGE_CURSOR, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE)))
					cls.hCursor = cursor;
		}
		cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
		cls.lpszClassName = L"MercatorWorldPreview";
		if(!RegisterClassW(&cls)) throw std::runtime_error("Cannot register preview window");
		RECT rect{0, 0, view.width, view.height + view.dock()};
		const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
		AdjustWindowRect(&rect, style, FALSE);
		view.hwnd = CreateWindowExW(0, cls.lpszClassName, L"Project Mercator - World Preview", style, CW_USEDEFAULT,
			CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, cls.hInstance, &view);
		if(!view.hwnd) throw std::runtime_error("Cannot create preview window");
		state.win_ptr->hwnd = view.hwnd;
		state.win_ptr->opengl_window_dc = GetDC(view.hwnd);
		view.controls.dpi = GetDpiForWindow(view.hwnd);
		if(!view.controls.dpi) view.controls.dpi = 96;
		if(!frontend_ui) {
			view.panel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 1, 1,
				view.hwnd, nullptr, cls.hInstance, nullptr);
			if(!view.panel) throw std::runtime_error("Cannot create preview panel");
			if(eu4) view.controls.create(view.hwnd, data.catalog);
			view.controls.set_font(view.panel);
		}
		view.resize_client();
		// Mercator's own capital dots (draw_markers) are a diagnostic: EU4 draws nothing like them, so they start off.
		view.markers = false;
		if(view.controls.markers) SendMessageW(view.controls.markers, BM_SETCHECK, view.markers ? BST_CHECKED : BST_UNCHECKED, 0);
		// EU4 always shows cities, forts, armies and their flags; the live window starts with them on (tests set their own).
		view.sites = eu4 && !verify;
		if(view.controls.sites) SendMessageW(view.controls.sites, BM_SETCHECK, view.sites ? BST_CHECKED : BST_UNCHECKED, 0);
#ifdef MERCATOR_EU4_PREVIEW
		std::filesystem::path height_path;
		preview_terrain_classes terrain_classes;
		if(imported) {
			trace("render configuration");
			const auto graphics_defines = read_pdx_asset(data.catalog.asset(L"common/defines.lua"));
			view.camera_settings = preview_camera_profile::from_defines(graphics_defines);
			view.lighting = preview_lighting::from_assets(graphics_defines,
				read_pdx_asset(data.catalog.asset(L"gfx/FX/constants.fxh")));
			const auto config = mercator::eu4::script::parse(read_pdx_asset(data.catalog.asset(L"map/default.map")));
			auto path = std::filesystem::path(simple_fs::utf8_to_native(config.scalar(0, "heightmap"))).lexically_normal();
			if(!path.empty() && !path.has_root_path() && std::find(path.begin(), path.end(), std::filesystem::path(L"..")) == path.end())
				height_path = data.catalog.asset(std::filesystem::path(L"map") / path);
			const auto terrain_path = data.catalog.asset(L"map/terrain.txt");
			terrain_classes = terrain_classes_from(mercator::eu4::script::parse(
				read_pdx_asset(terrain_path), mercator::eu4::display_path(terrain_path)));
		}
		trace("OpenGL initialization");
		view.initialize(imported ? &imported->snapshot.geography.river_indices : nullptr,
			imported ? &imported->snapshot.geography.terrain_indices : nullptr, height_path, terrain_classes);
		if(imported) {
			// EU4's strait crossings: map/adjacencies.csv rows of type sea. A row's start and stop points (map pixels,
			// y up) are the crossing's ends; rows without them join the two provinces' closest coastal texels.
			trace("strait crossings");
			auto const& raster = view.state.map_state.map_data;
			auto const& ids = raster.province_id_map;
			const auto width = int(raster.size_x), height = int(raster.size_y);
			const auto config = mercator::eu4::script::parse(read_pdx_asset(data.catalog.asset(L"map/default.map")));
			const auto adjacency_name = config.scalar(0, "adjacencies");
			std::vector<std::pair<glm::vec2, glm::vec2>> crossings;
			if(!adjacency_name.empty() && ids.size() == size_t(width) * height) {
				const auto text = read_pdx_asset(data.catalog.asset(std::filesystem::path(L"map") /
					std::filesystem::path(simple_fs::utf8_to_native(adjacency_name))));
				const auto coastal = [&](unsigned original) {
					std::vector<glm::vec2> out;
					if(original >= imported->snapshot.map.provinces.size() || original >= imported->source_to_map.size()) return out;
					auto const& geo = imported->snapshot.map.provinces[original];
					const auto compact = imported->source_to_map[original];
					if(!compact) return out;
					for(int y = std::max(0, int(geo.min_y)); y <= std::min(height - 1, int(geo.max_y)); ++y)
						for(int x = std::max(0, int(geo.min_x)); x <= std::min(width - 1, int(geo.max_x)); ++x) {
							if(ids[size_t(y) * width + x] != compact) continue;
							bool edge = false;
							for(const auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
								const int nx = (x + dx + width) % width, ny = std::clamp(y + dy, 0, height - 1);
								if(ids[size_t(ny) * width + nx] != compact) edge = true;
							}
							if(edge) out.emplace_back(float(x) + .5f, float(y) + .5f);
						}
					return out;
				};
				std::istringstream lines{std::string(text)};
				for(std::string line; std::getline(lines, line);) {
					std::vector<std::string> field;
					std::string cell;
					std::istringstream row(line);
					while(std::getline(row, cell, ';')) field.push_back(cell);
					if(field.size() < 8 || field[2] != "sea") continue;
					const auto number = [](std::string const& v) { char* parsed = nullptr; const long r = std::strtol(v.c_str(), &parsed, 10); return parsed != v.c_str() ? r : -1L; };
					const long from = number(field[0]), to = number(field[1]);
					const long sx = number(field[4]), sy = number(field[5]), ex = number(field[6]), ey = number(field[7]);
					if(from <= 0 || to <= 0) continue;
					if(sx >= 0 && sy >= 0 && ex >= 0 && ey >= 0) {
						crossings.emplace_back(glm::vec2(float(sx), float(height - sy)), glm::vec2(float(ex), float(height - ey)));
						continue;
					}
					const auto a = coastal(unsigned(from)), b = coastal(unsigned(to));
					if(a.empty() || b.empty()) continue;
					float best = std::numeric_limits<float>::max();
					std::pair<glm::vec2, glm::vec2> ends;
					for(auto const& p : a)
						for(auto const& q : b) {
							const auto d = glm::distance(p, q);
							if(d < best) { best = d; ends = {p, q}; }
						}
					crossings.push_back(ends);
				}
			}
			view.boundaries.set_straits(crossings);
		}
#else
		view.initialize();
#endif
		if(eu4 && !modded) view.labels.configure_atlas(preview_stock_font_sampler);
		if(frontend_ui) {
#ifdef MERCATOR_EU4_PREVIEW
			auto path = data.catalog.asset(L"interface/mercator_campaign.gui");
			if(path.empty()) path = std::filesystem::path(argv[2]) / L"assets/eu4-preview/campaign.gui";
			wchar_t* requested = nullptr;
			size_t requested_size = 0;
			if(_wdupenv_s(&requested, &requested_size, L"MERCATOR_UI_LAYOUT") == 0 && requested) {
				std::unique_ptr<wchar_t, decltype(&std::free)> value(requested, std::free);
				if(*value.get()) path = value.get();
			}
			auto layout = parse_preview_ui(read_ui_script(path));
			if(!layout.find(0, "mercator_campaign"))
				throw std::runtime_error("Campaign GUI is missing the mercator_campaign window: " + mercator::eu4::display_path(path));
			data.catalog.interface_layouts.insert_or_assign("mercator_campaign", std::move(layout));
#endif
			view.frontend.initialize(data.catalog, [&](auto const& path, auto& w, auto& h) {
				return view.load_preview_dds(path, w, h);
			});
#ifdef MERCATOR_EU4_PREVIEW
			// Optional layout-authoring aid: lists the installed province view geometry and the
			// decoded size of every sprite the campaign layout references. Asset bodies are not written.
			wchar_t* dump_path = nullptr;
			size_t dump_size = 0;
			if(_wdupenv_s(&dump_path, &dump_size, L"MERCATOR_UI_DUMP") == 0 && dump_path) {
				std::unique_ptr<wchar_t, decltype(&std::free)> owned(dump_path, std::free);
				std::ofstream dump{std::filesystem::path(owned.get()), std::ios::app};
				dump << "== campaign layout " << mercator::eu4::display_path(path) << '\n';
				for(auto const* name : {"provinceview"}) {
					const auto found = data.catalog.interface_layouts.find(name);
					if(found == data.catalog.interface_layouts.end()) continue;
					auto const& widgets = found->second.widgets;
					for(size_t i = 1; i < widgets.size(); ++i) {
						auto const& w = widgets[i];
						int depth = 0;
						for(auto p = w.parent; p; p = widgets[p].parent) ++depth;
						dump << name << ' ' << std::string(size_t(depth) * 2, ' ') << w.type << ' ' << w.name << " pos=" << w.x << ',' << w.y
							<< " size=" << w.width << 'x' << w.height << " sprite=" << w.sprite << " font=" << w.font
							<< " orient=" << int(w.anchor) << " text=" << w.text << '\n';
					}
				}
				for(auto const& [sprite_name, sprite] : data.catalog.interface_sprites) {
					const auto extent = view.frontend.sprite_extent(sprite_name);
					if(extent) dump << "loaded " << sprite_name << ' ' << extent->first << 'x' << extent->second
						<< " frames=" << view.frontend.sprite_frames(sprite_name) << '\n';
				}
				for(auto const& [sprite_name, sprite] : data.catalog.interface_sprites) {
					const auto folded = preview_ui_fold(sprite_name);
					for(auto const* key : {"religion", "resources", "trade_good", "fort", "capital", "close", "building", "development",
							"provinceview", "province_", "core", "claim", "culture", "terrain"})
						if(folded.find(key) != folded.npos) {
							dump << "defined " << sprite_name << " frames=" << sprite.frames << " border=" << sprite.border_x << ',' << sprite.border_y << '\n';
							break;
						}
				}
				for(auto const& missing : view.frontend.missing_campaign_sprites()) dump << "missing " << missing << '\n';
			}
#endif

		}
		view.fit();
		view.captions = eu4 && (!verify || frontend_ui) && view.captions_loaded;
		view.raised_terrain = !verify || parity || frontend_ui;
		view.perspective_view = eu4 && (!verify || parity || frontend_ui) && !overhead;
		view.light_terrain = !verify || parity || frontend_ui;
		view.animate_water = !verify || parity || frontend_ui;
		view.show_rivers = !verify || parity || frontend_ui;
		view.update_label();
		const auto ready = std::chrono::steady_clock::now();
#ifdef MERCATOR_EU4_PREVIEW
		if(frontend_ui) {
			campaign_start_setup();
			// A launch with no capture opens on EU4's main menu; captures and tests start in the country selection. It opens
			// after the loading's fit and view setup above, which would otherwise replace the menu camera (NFrontend) with the
			// whole flat map, and after the terrain has loaded, so the menu shows the terrain map mode.
			if(!verify) view.open_main_menu();
			start_tag_campaign(true);
			// MERCATOR_LAUNCH_CAPTURE=<file.bmp>: the first frame of a normal launch (the main menu, or the MERCATOR_START_TAG
			// campaign), saved, then exit: checks what a player sees on launch without a desktop (with MERCATOR_HIDDEN_WINDOW).
			if(wchar_t launch_capture[512] = {}; !verify && GetEnvironmentVariableW(L"MERCATOR_LAUNCH_CAPTURE", launch_capture, DWORD(std::size(launch_capture)))) {
				view.draw();
				view.draw();
				glFinish();
				view.capture(launch_capture);
				return 0;
			}
			// MERCATOR_CLOCK_PROFILE=<days>: run that many days through update_calendar at full speed and write the time each step
			// took (milliseconds, totals) to stderr.
			if(char days_text[16] = {}; GetEnvironmentVariableA("MERCATOR_CLOCK_PROFILE", days_text, sizeof(days_text))) run_clock_days(days_text);
			// MERCATOR_MAP_CAPTURE=<file.bmp>: the political map with country names after MERCATOR_CLOCK_PROFILE's days, at
			// MERCATOR_MAP_CAPTURE_SIZE (WIDTHxHEIGHT, default 2560x1280), without the interface.
			if(wchar_t capture_path[512] = {}; GetEnvironmentVariableW(L"MERCATOR_MAP_CAPTURE", capture_path, DWORD(std::size(capture_path)))) {
				glm::ivec2 size{2560, 1280};
				if(char text[32] = {}; GetEnvironmentVariableA("MERCATOR_MAP_CAPTURE_SIZE", text, sizeof(text))) std::sscanf(text, "%dx%d", &size.x, &size.y);
				// The interface goes first: the buffer's height and the capture's read row both follow its dock.
				view.frontend.active = false;
				parity_framebuffer target;
				target.resize(view, size);
				view.perspective_view = view.raised_terrain = false;
				view.captions = true;
				view.select_map_mode(preview_map_mode::political);
				view.fit();
				view.draw();
				view.draw(); // the first draw lays out the changed countries' labels
				glFinish();
				view.capture(capture_path);
				// MERCATOR_MAP_CAPTURE_LAYERS: also without trees, and with trees but without their map-colour tint.
				if(GetEnvironmentVariableW(L"MERCATOR_MAP_CAPTURE_LAYERS", nullptr, 0)) {
					const std::filesystem::path base(capture_path);
					const auto named = [&](wchar_t const* suffix) { return base.parent_path() / (base.stem().wstring() + suffix + base.extension().wstring()); };
					view.use_tree_geography = false;
					view.draw(); glFinish(); view.capture(named(L"-no-tree-tint"));
					view.use_tree_geography = true;
					view.show_vegetation = false;
					view.draw(); glFinish(); view.capture(named(L"-no-trees"));
					view.show_vegetation = true;
				}
			}
			write_units_dump();
			// MERCATOR_MAP_DUMP=<file>: each province's EU4 id, area, region, superregion, continent, trade node, coastal, HRE,
			// water and neighbours (EU4 ids), for prototyping AI scores against a save.
			if(char map_path[512] = {}; GetEnvironmentVariableA("MERCATOR_MAP_DUMP", map_path, sizeof(map_path))) {
				std::ofstream map_dump(map_path);
				auto const& c = data.catalog;
				const auto id_of = [&](size_t q) { return q < c.source_ids.size() ? unsigned(c.source_ids[q]) : 0u; };
				for(size_t p = 1; p < c.province_profiles.size(); ++p) {
					auto const& pr = c.province_profiles[p];
					map_dump << id_of(p) << " " << (pr.area_key.empty() ? "-" : pr.area_key) << " " << (pr.region_key.empty() ? "-" : pr.region_key) << " "
						<< (pr.superregion_key.empty() ? "-" : pr.superregion_key) << " " << (pr.continent_key.empty() ? "-" : pr.continent_key) << " "
						<< pr.trade_node_index << " " << int(pr.coastal) << " " << int(pr.hre) << " " << int(p < c.water_province.size() ? c.water_province[p] : 0)
						<< " " << (p < c.army_positions.size() ? c.army_positions[p].x : -1.f) << " " << (p < c.army_positions.size() ? c.army_positions[p].y : -1.f)
						<< " port " << (p < c.port_positions.size() ? c.port_positions[p].x : -1.f) << " " << (p < c.port_positions.size() ? c.port_positions[p].y : -1.f) << " :";
					if(p < c.neighbors.size()) for(const auto q : c.neighbors[p]) map_dump << " " << id_of(q);
					map_dump << "\n";
				}
			}
			// MERCATOR_EXACT_DUMP=<file>: the values an EU4 save stores, as Mercator works them out, one per line under the
			// save's own key ("c TAG key value", "p <EU4 province id> key value"), for tools/eu4_parity/exact_check.py. Taken
			// after MERCATOR_CLOCK_PROFILE's days, so a run of the days a save is past the start compares with that save.
			// MERCATOR_IMPORT_STATE=<file>: the day-zero check (eu4_preview_save_state.hpp) lays a save's inputs over the state
			// before the dump, so the dump's derived values are recomputed from the save's own inputs.
			if(char state_path[512] = {}; GetEnvironmentVariableA("MERCATOR_IMPORT_STATE", state_path, sizeof(state_path)))
				preview_import_save_state(data.catalog, state_path);
			if(char exact_path[512] = {}; GetEnvironmentVariableA("MERCATOR_EXACT_DUMP", exact_path, sizeof(exact_path))) {
				auto const& cat = data.catalog;
				std::ofstream out(exact_path);
				out.precision(10);
				std::vector<double> raw(cat.countries.size()), tax(cat.countries.size()), unrest_sum(cat.countries.size()), autonomy_sum(cat.countries.size());
				std::vector<unsigned> cities(cat.countries.size()), ports(cat.countries.size());
				for(size_t p = 1; p < cat.province_profiles.size() && p < cat.owners.size(); ++p) {
					auto const& prof = cat.province_profiles[p];
					if(prof.kind != preview_province_kind::land) continue;
					const auto unrest = preview_province_unrest(cat, uint16_t(p)).total;
					out << "p " << prof.original_id << " base_tax " << prof.development[0] << "\n";
					out << "p " << prof.original_id << " base_production " << prof.development[1] << "\n";
					out << "p " << prof.original_id << " base_manpower " << prof.development[2] << "\n";
					out << "p " << prof.original_id << " local_autonomy " << prof.local_autonomy << "\n";
					const auto o = cat.owners[p];
					if(!o || o >= cat.countries.size()) continue;
					raw[o] += prof.development[0] + prof.development[1] + prof.development[2];
					tax[o] += prof.development[0];
					unrest_sum[o] += unrest;
					// The save's average_autonomy counts the capital at CAPITAL_MAX_AUTONOMY (0): Bremen's one province holds 49.7
					// and averages 0, Rzeczyca's two (49.7 and its capital) 24.85 (1445 save).
					autonomy_sum[o] += cat.countries[o].capital == p ? 0.0 : prof.local_autonomy;
					++cities[o];
					ports[o] += prof.coastal;
				}
				for(unsigned id = 1; id < cat.countries.size(); ++id) {
					auto const& k = cat.countries[id];
					if(!k.owned) continue;
					auto put = [&](char const* key, double v) { out << "c " << k.tag << " " << key << " " << v << "\n"; };
					// A native tribe's three developments count in its raw development (1444.11.13 save: all 122 tribes 3 above
					// their provinces' sum; eu4.exe's development sum FUN_1403f5510 reads the same three fields).
					{ const auto tribe = preview_tribe_development(cat, id); put("raw_development", raw[id] + tribe[0] + tribe[1] + tribe[2]); }
					put("base_tax", tax[id]);
					put("num_of_cities", cities[id]);
					if(cities[id]) { put("average_unrest", unrest_sum[id] / cities[id]); put("average_autonomy", autonomy_sum[id] / cities[id]); }
					put("max_manpower", k.economy.max_manpower / 1000.0);
					put("max_sailors", k.economy.max_sailors);
					put("manpower", k.military.manpower / 1000.0);
					put("sailors", k.military.sailors);
					put("treasury", k.military.treasury);
					put("prestige", k.prestige);
					put("stability", k.stability);
					put("legitimacy", k.legitimacy);
					put("army_tradition", k.military.army_tradition);
					put("navy_tradition", k.navy_tradition);
					put("navy_strength", preview_navy_strength(cat, id));
					put("ai_land_strength", preview_ai_land_strength(cat, id));
					put("mercantilism", k.mercantilism);
					put("splendor", k.splendor);
					put("num_of_allies", double(k.allies.size()));
					put("num_of_subjects", double(std::ranges::count_if(cat.countries, [&](auto const& c) { return c.owned && c.overlord == id; })));
					// The month's table in eu4.exe's slots (lastmonthincometable / lastmonthexpensetable).
					const auto l = preview_monthly_ledger(cat, id);
					put("income_0", l.tax); put("income_1", l.production); put("income_2", l.trade); put("income_3", l.gold);
					put("expense_0", l.advisors); put("expense_1", l.interest); put("expense_2", l.state); put("expense_6", l.army);
					put("expense_7", l.fleet); put("expense_8", l.forts); put("expense_10", l.missionaries); put("expense_27", l.root_out);
				}
				// g TAG good amount count: each country's goods produced and the provinces producing it, as
				// the save's produced_goods_value (an amount despite its name: ABB's grain 0.38 is 0.95 / price 2.5) and
				// num_of_goods_produced hold them, to split production income into the goods and the price, efficiency and
				// autonomy applied after (tools/eu4_parity/production_check.py).
				{
					std::map<std::pair<unsigned, std::string>, std::pair<double, int>> goods;
					for(size_t p = 1; p < cat.province_profiles.size() && p < cat.owners.size() && p < cat.province_goods_produced.size(); ++p) {
						auto const& prof = cat.province_profiles[p];
						if(prof.kind != preview_province_kind::land || !cat.owners[p] || prof.goods_key.empty()) continue;
						auto& g = goods[{cat.owners[p], prof.goods_key}];
						g.first += cat.province_goods_produced[p];
						++g.second;
					}
					for(auto const& [key, v] : goods) out << "g " << cat.countries[key.first].tag << " " << key.second << " " << v.first << " " << v.second << "\n";
				}
				// pp ID goods price efficiency keep production: each owned province's production terms (goods x price x
				// (1 + efficiency) x keep, keep = 1 - autonomy with the capital's at 0), monthly production, for explaining a
				// production miss term by term (production_check.py --show).
				for(size_t p = 1; p < cat.province_profiles.size() && p < cat.owners.size() && p < cat.province_production.size(); ++p) {
					auto const& prof = cat.province_profiles[p];
					const auto o = cat.owners[p];
					if(prof.kind != preview_province_kind::land || !o || o >= cat.countries.size()) continue;
					auto const& k = cat.countries[o];
					out << "pp " << prof.original_id << " " << cat.province_goods_produced[p] << " " << prof.goods_base_price << " "
						<< preview_country_modifier(k, "production_efficiency") + (p < cat.province_local_efficiency.size() ? cat.province_local_efficiency[p] : 0.0) << " "
						<< 1.0 - (k.capital == p ? 0.0 : prof.local_autonomy) / 100.0 << " " << cat.province_production[p] / 12.0 << "\n";
				}
				// n NODE value retained: trade nodes (eu4_preview_trade.hpp), compared with the save's trade node values.
				if(std::getenv("MERCATOR_TRADE_DUMP")) {
					const auto trade = preview_compute_trade(cat);
					for(size_t n = 1; n < trade.node_value.size() && n < cat.trade_node_names.size(); ++n) {
						std::string name; for(const auto ch : cat.trade_node_names[n]) name += char(ch);
						out << "n " << name << " " << trade.node_value[n] << " " << trade.node_retained[n] << '\n';
						for(auto const& [c, power] : trade.power[n]) if(c < cat.countries.size()) out << "np " << name << " " << cat.countries[c].tag << " " << power << '\n';
					}
					for(auto const& k : cat.countries) for(auto const& m : k.merchants_placed) if(m.node && m.node < cat.trade_node_names.size() && !m.days_left) { std::string name; for(const auto ch : cat.trade_node_names[m.node]) name += char(ch); out << "nm " << name << " " << k.tag << " " << int(m.steer) << '\n'; }
				}
				// a A B attitude: the AI attitudes Mercator decides (eu4_preview_ai_attitude.hpp), compared with the save's
				// active_relations attitudes.
				for(unsigned a = 1; a < cat.countries.size(); ++a)
					if(cat.countries[a].owned)
						for(unsigned b = 1; b < cat.countries.size(); ++b)
							if(const auto att = preview_ai_attitude(cat, a, b); !att.empty())
								out << "a " << cat.countries[a].tag << " " << cat.countries[b].tag << " " << att << '\n';
				// MERCATOR_DECLARE_PROBE=A,B: declare A's war on B (preview_declare_war), write its sides as
				// "w attackers ... | defenders ...", and restore the wars and stability as they were.
				if(char probe[64] = {}; GetEnvironmentVariableA("MERCATOR_DECLARE_PROBE", probe, sizeof(probe))) {
					std::string text(probe);
					const auto comma = text.find(',');
					const auto find = [&](std::string const& tag) { const auto f = data.catalog.tag_index.find(tag); return f == data.catalog.tag_index.end() ? 0u : unsigned(f->second); };
					const unsigned a = comma == std::string::npos ? 0 : find(text.substr(0, comma));
					const unsigned b = comma == std::string::npos ? 0 : find(text.substr(comma + 1));
					if(a && b) {
						auto& c = data.catalog;
						const auto saved_wars = c.wars; const double stab = c.countries[a].stability;
						{
							std::vector<std::vector<uint16_t>> owned(c.countries.size());
							for(size_t p = 1; p < c.owners.size() && p < c.province_profiles.size(); ++p)
								if(c.owners[p] && c.owners[p] < owned.size() && c.province_profiles[p].kind == preview_province_kind::land) owned[c.owners[p]].push_back(uint16_t(p));
							const auto f = preview_ai_war_feasibility(c, owned, a, b, view.map_size_texels());
							out << "wf L " << f.L << " N " << f.N << " r " << f.r << " naval " << f.naval_share << " possible " << f.possible << " easy " << f.easy << '\n';
						}
						preview_declare_war(c, a, b);
						for(const auto x : c.countries[b].allies) out << "wa " << c.countries[x].tag << " defends " << c.countries[b].tag << " score " << preview_call_to_arms_score(c, x, b, c.wars.back().attackers, true) << '\n';
						for(const auto x : c.countries[a].allies) out << "wa " << c.countries[x].tag << " attacks with " << c.countries[a].tag << " score " << preview_call_to_arms_score(c, x, a, c.wars.back().defenders, false) << '\n';
						out << "w attackers";
						for(const auto x : c.wars.back().attackers) out << " " << c.countries[x].tag;
						out << " | defenders";
						for(const auto x : c.wars.back().defenders) out << " " << c.countries[x].tag;
						out << '\n';
						c.wars = saved_wars; preview_set_stability(c, a, stab);
					}
				}
				// r A B trust: start trust (preview_start_trust) where it is not 50, against the save's trust_value.
				for(unsigned a = 1; a < cat.countries.size(); ++a)
					if(cat.countries[a].owned)
						for(unsigned b = 1; b < cat.countries.size(); ++b)
							if(cat.countries[b].owned)
								if(const auto t = preview_start_trust(cat, a, b); t != 50.0)
									out << "r " << cat.countries[a].tag << " " << cat.countries[b].tag << " " << t << '\n';
				// n A B V: the antagonism RebuildEnemyList adds (preview_ai_enemy_antagonism), compared with the save's ai antagonize.
				{
					const auto inputs = preview_threat_inputs(cat);
					for(unsigned a = 1; a < cat.countries.size(); ++a)
						if(cat.countries[a].owned)
							for(auto const& [x, v] : preview_ai_enemy_antagonism(cat, inputs.provinces, a))
								out << "n " << cat.countries[a].tag << " " << cat.countries[x].tag << " " << v << '\n';
				}
				// t A B threat V: the AI threat list (eu4_preview_ai_threat.hpp), compared with the save's ai threat values.
				if(std::getenv("MERCATOR_THREAT_DUMP")) {
					const auto inputs = preview_threat_inputs(cat);
					std::vector<std::vector<uint16_t>> owned(cat.countries.size());
					for(size_t p = 1; p < cat.owners.size() && p < cat.province_profiles.size(); ++p)
						if(cat.owners[p] && cat.owners[p] < owned.size() && cat.province_profiles[p].kind == preview_province_kind::land) owned[cat.owners[p]].push_back(uint16_t(p));
					for(unsigned a = 1; a < cat.countries.size(); ++a)
						for(auto const& e : preview_ai_threat_list(cat, inputs, owned, a, view.map_size_texels())) {
							out << "t " << cat.countries[a].tag << " " << cat.countries[e.b].tag << " threat " << e.value << " " << e.base << " " << e.near_add
								<< " " << e.distance << " " << e.cb << " " << e.ratio << " " << e.far_scale;
							for(const auto x : e.terms) out << " " << x;
							out << '\n';
						}
					// f A B V: the AI befriend list (preview_ai_befriend_list), compared with the save's ai befriend values.
					std::vector<std::vector<preview_threat_entry>> threats(cat.countries.size());
					std::vector<std::vector<uint16_t>> borders(cat.countries.size());
					for(unsigned a = 1; a < cat.countries.size(); ++a) {
						threats[a] = preview_ai_threat_list(cat, inputs, owned, a, view.map_size_texels());
						borders[a] = preview_border_provinces(cat, owned, a);
					}
					for(unsigned a = 1; a < cat.countries.size(); ++a)
						for(auto const& [b, v] : preview_ai_befriend_list(cat, inputs, borders, threats, a, view.map_size_texels()))
							out << "f " << cat.countries[a].tag << " " << cat.countries[b].tag << " befriend " << v << '\n';
				}
				// MERCATOR_RIVAL_DUMP: v A B V, the AI rival candidates (preview_ai_rival_candidates), compared with the save's ai
				// rival = { id value }; rv A B, the rivals held.
				if(std::getenv("MERCATOR_RIVAL_DUMP")) {
					const auto inputs = preview_threat_inputs(cat);
					std::vector<std::vector<uint16_t>> owned(cat.countries.size()), owned_all(cat.countries.size());
					for(size_t p = 1; p < cat.owners.size() && p < cat.province_profiles.size(); ++p)
						if(cat.owners[p] && cat.owners[p] < owned.size()) {
							owned_all[cat.owners[p]].push_back(uint16_t(p));
							if(cat.province_profiles[p].kind == preview_province_kind::land) owned[cat.owners[p]].push_back(uint16_t(p));
						}
					std::vector<std::vector<uint16_t>> borders(cat.countries.size());
					for(unsigned a = 1; a < cat.countries.size(); ++a)
						if(inputs.provinces[a]) { borders[a] = preview_border_provinces(cat, owned, a); std::ranges::sort(borders[a]); }
					preview_rival_context rx{&inputs, &borders, &owned_all, view.map_size_texels()};
					preview_rival_context_fill(cat, rx);
					for(unsigned a = 1; a < cat.countries.size(); ++a) {
						for(auto const& [b, v] : preview_ai_rival_candidates(cat, rx, a))
							out << "v " << cat.countries[a].tag << " " << cat.countries[b].tag << " " << v << " rs " << preview_ai_relative_strength(cat, rx, a, b, true) << '\n';
						for(auto const& [b, day] : cat.countries[a].rivals) out << "rv " << cat.countries[a].tag << " " << cat.countries[b].tag << '\n';
						for(const auto b : cat.countries[a].royal_marriages) if(a < b) out << "rm " << cat.countries[a].tag << " " << cat.countries[b].tag << '\n';
						for(auto const& op : cat.countries[a].opinions)
							if(op.modifier == "improved_relation" && op.target < cat.countries.size()) out << "imp " << cat.countries[a].tag << " " << cat.countries[op.target].tag << " " << op.value << '\n';
						for(const auto b : cat.countries[a].improving) out << "improving " << cat.countries[a].tag << " " << cat.countries[b].tag << '\n';
					}
					// With MERCATOR_RIVAL_DUMP=<file of "A B" lines>: w A B reason, why each pair is or is not a candidate.
					if(std::ifstream pairs(std::getenv("MERCATOR_RIVAL_DUMP")); pairs)
						for(std::string a_tag, b_tag; pairs >> a_tag >> b_tag;) {
							const auto ia = cat.tag_index.find(a_tag), ib = cat.tag_index.find(b_tag);
							if(ia == cat.tag_index.end() || ib == cat.tag_index.end()) continue;
							std::string why;
							preview_ai_rival_candidate_value(cat, rx, ia->second, ib->second, &why);
							out << "w " << a_tag << " " << b_tag << " " << why << '\n';
						}
				}
			}
			// MERCATOR_ECONOMY_DUMP=<file>: every country's start economy, for comparing with a save.
			char path[512] = {};
			if(GetEnvironmentVariableA("MERCATOR_ECONOMY_DUMP", path, sizeof(path))) {
				std::ofstream dump(path);
				for(auto const& k : data.catalog.countries)
					if(k.owned) dump << k.tag << " " << k.economy.max_manpower << " " << k.economy.max_sailors << " " << k.economy.monthly_tax << " "
						<< k.economy.monthly_production << " " << k.economy.land_force_limit << " " << k.economy.naval_force_limit << " "
						<< preview_country_modifier(k, "global_tax_modifier") << " " << preview_country_modifier(k, "global_tax_income") << " "
						<< preview_country_modifier(k, "production_efficiency") << " " << preview_country_modifier(k, "global_trade_goods_size_modifier") << " "
						<< k.prestige << " " << k.legitimacy << " " << k.stability << " " << k.military.treasury << " " << k.military.power[0] << " "
						<< k.military.power[1] << " " << k.military.power[2] << " " << k.corruption << " " << k.military.army_tradition << " "
						<< [&] { const auto id = unsigned(&k - data.catalog.countries.data()); const auto l = preview_monthly_ledger(data.catalog, id);
							return std::to_string(l.advisors) + " " + std::to_string(l.state) + " " + std::to_string(l.interest) + " " + std::to_string(l.forts) + " " +
								std::to_string(l.army) + " " + std::to_string(l.fleet); }() << " " << k.economy.monthly_gold << " "
							<< [&] { const auto id = size_t(&k - data.catalog.countries.data()); return id < data.catalog.country_trade_income.size() ? data.catalog.country_trade_income[id] : -1.0; }()
								<< " " << preview_country_modifier(k, "yearly_corruption") << "\n";
				if(const char* undecided_path = std::getenv("MERCATOR_UNDECIDED_DUMP"); undecided_path && preview_undecided_keys) {
					std::vector<std::pair<size_t, std::string>> keys;
					for(auto const& [k, n] : *preview_undecided_keys) keys.emplace_back(n, k);
					std::ranges::sort(keys, std::greater{});
					std::ofstream out(undecided_path);
					for(auto const& [n, k] : keys) out << n << " " << k << "\n";
				}
				// missionary TAG <EU4 province id>: the missionaries at work.
				for(auto const& m : data.catalog.missionaries)
					if(m.country < data.catalog.countries.size() && m.province < data.catalog.province_profiles.size())
						dump << "missionary " << data.catalog.countries[m.country].tag << " " << data.catalog.province_profiles[m.province].original_id << "\n";
				// adv TAG budget=B seat:type:skill ... | pool type:category:skill ...: the advisors and the pool to hire from.
				for(auto const& k : data.catalog.countries)
					if(k.owned) {
						dump << "adv " << k.tag << " budget=" << k.advisor_budget;
						for(size_t seat = 0; seat < k.advisors.size(); ++seat) if(k.advisors[seat]) dump << " " << seat << ":" << k.advisors[seat]->type << ":" << k.advisors[seat]->skill;
						dump << " |";
						for(auto const& a : k.advisor_pool) dump << " " << a.type << ":" << a.category << ":" << a.skill;
						dump << "\n";
					}
				// tech TAG adm dip mil power_adm power_dip power_mil gain_adm gain_dip gain_mil: technology, power held, the month's gain.
				for(auto const& k : data.catalog.countries)
					if(k.owned) dump << "tech " << k.tag << " " << k.tech[0] << " " << k.tech[1] << " " << k.tech[2] << " " << k.military.power[0] << " " << k.military.power[1] << " " << k.military.power[2] << " " << preview_monthly_power(data.catalog.defines, k, 0) << " " << preview_monthly_power(data.catalog.defines, k, 1) << " " << preview_monthly_power(data.catalog.defines, k, 2) << "\n";
				// ledger TAG <19 income slots> | <38 expense slots>: the cumulative ledger (military_values::income_book).
				for(auto const& k : data.catalog.countries)
					if(k.owned) {
						dump << "ledger " << k.tag;
						for(const double v : k.military.income_book) dump << " " << v;
						dump << " |";
						for(const double v : k.military.expense_book) dump << " " << v;
						dump << "\n";
					}
				// yearledger TAG ...: the same slots as EU4's rolling table would hold them (military_values::income_closed + the start).
				for(auto const& k : data.catalog.countries)
					if(k.owned) {
						dump << "yearledger " << k.tag;
						for(size_t i = 0; i < k.military.income_book.size(); ++i) dump << " " << k.military.income_closed[i] + k.military.income_start[i];
						dump << " |";
						for(size_t i = 0; i < k.military.expense_book.size(); ++i) dump << " " << k.military.expense_closed[i] + k.military.expense_start[i];
						dump << "\n";
					}
				// MERCATOR_ESTATE_DRIFT=<months>: estate loyalty after that many months of drift alone (no events or AI), for
				// comparing with a later save. Changes the catalog: for dump runs only.
				char months_text[16] = {};
				if(GetEnvironmentVariableA("MERCATOR_ESTATE_DRIFT", months_text, sizeof(months_text))) {
					for(int m = std::atoi(months_text); m > 0; --m) { static std::mt19937 drift_dice(1444); preview_fill_advisor_pools(data.catalog, int(data.catalog.today), drift_dice); { const auto month_start = data.catalog.today; for(int day = 0; day < 30; ++day) { data.catalog.today = preview_day(month_start + day); preview_ai_reforms(data.catalog, preview_calendar_year(data.catalog), drift_dice); } data.catalog.today = month_start; }preview_ai_maintenance(data.catalog, 0); preview_ai_privileges(data.catalog, 0); preview_ai_advisors(data.catalog, 0); preview_ai_merchants(data.catalog, 0, false); for(auto& k : data.catalog.countries) for(auto& t : k.merchants_placed) t.days_left = t.days_left > 30 ? uint16_t(t.days_left - 30) : uint16_t(0); preview_estate_loyalty_month(data.catalog); preview_autonomy_month(data.catalog); data.catalog.today += 30; }
					for(auto const& k : data.catalog.countries)
						if(k.owned)
							for(size_t e = 0; e < k.estate_keys.size() && e < k.estate_loyalty.size(); ++e)
								dump << "loyalty " << k.tag << " " << k.estate_keys[e] << " " << k.estate_loyalty[e] << " " << preview_estate_equilibrium(data.catalog, unsigned(&k - data.catalog.countries.data()), e) << " land=" << (e < k.estate_land.size() ? k.estate_land[e] : -1.0) << " influence=" << (e < k.estate_influence.size() ? k.estate_influence[e] : -1.0) << "\n";
					for(auto const& k : data.catalog.countries)
						if(k.owned) { dump << "advisors " << k.tag << " " << std::ranges::count_if(k.advisors, [](auto const& a) { return a.has_value(); }) << " pool=" << k.advisor_pool.size(); for(auto const& a : k.advisors) if(a) dump << " " << a->type << ":" << a->skill; dump << "\n"; dump << "privileges " << k.tag; dump << " crown=" << k.crown_land << " heir=" << !k.heir.empty() << " devotion=" << k.gov_devotion; for(auto const& pk : k.privilege_keys) dump << " " << pk; dump << "\n"; dump << "merchants " << k.tag << " " << k.merchants; for(auto const& t : k.merchants_placed) dump << " " << t.node << ":" << t.steer << ":" << t.direction; dump << "\n"; }
				}
				// MERCATOR_PROVINCE_DUMP=<tag>: that country's provinces (raw goods, price, local efficiency, production, tax).
				char tag[16] = {};
				// MERCATOR_PROVINCE_DUMP=ALL: every owned province's autonomy and unrest (with its culture and religion parts).
				if(GetEnvironmentVariableA("MERCATOR_PROVINCE_DUMP", tag, sizeof(tag)) && std::string_view(tag) == "ALL") {
					std::vector<double> node_local(data.catalog.trade_node_names.size(), 0.0);
					for(size_t p = 1; p < data.catalog.province_profiles.size() && p < data.catalog.province_trade_value.size(); ++p)
						if(const auto n = data.catalog.province_profiles[p].trade_node_index; n && n < node_local.size()) node_local[n] += data.catalog.province_trade_value[p] / 12.0;
					for(size_t n = 1; n < node_local.size(); ++n)
						dump << "node " << simple_fs::native_to_utf8(data.catalog.trade_node_names[n]) << " local=" << node_local[n] << " total="
							<< (n < data.catalog.trade_node_value.size() ? data.catalog.trade_node_value[n] : -1.0) << " kept="
							<< (n < data.catalog.trade_node_retained.size() ? data.catalog.trade_node_retained[n] : -1.0) << "\n";
					// merchant TAG node collect|steer|travel: each placed merchant, for the save's has_trader / type=1 entries.
					for(auto const& k : data.catalog.countries)
						if(k.owned)
							for(auto const& m : k.merchants_placed)
								if(m.node < data.catalog.trade_node_names.size())
									dump << "merchant " << k.tag << " " << simple_fs::native_to_utf8(data.catalog.trade_node_names[m.node]) << " "
										<< (m.days_left ? "travel" : m.steer ? "steer" : "collect") << "\n";
					// mods TAG name...: the country's modifiers (timed and permanent) and ruler modifiers, for the save's modifier lists.
					for(auto const& k : data.catalog.countries) {
						if(!k.owned) continue;
						dump << "mods " << k.tag;
						for(auto const& m : k.timed_modifiers) dump << " " << m.name;
						for(auto const& m : k.ruler_modifiers) dump << " " << m;
						for(auto const& m : k.missions) if(m.completed) dump << " mission:" << m.key;
						dump << "\n";
					}
					// MERCATOR_WANT_AT_DUMP=1: recompute every AI's wanted provinces now (for comparing with a save a few days in).
					if(std::getenv("MERCATOR_WANT_AT_DUMP"))
						for(unsigned id = 1; id < data.catalog.countries.size(); ++id)
							if(data.catalog.countries[id].owned)
								preview_ai_mission_wants(data.catalog, id, int(state.current_date.to_ymd(state.start_date).year));
					// conq TAG id:value ...: the AI's wanted provinces (EU4 ids), for the save's ai conquer_prov.
					for(auto const& k : data.catalog.countries) {
						if(!k.owned || (k.ai_wanted.empty() && k.ai_scored.empty())) continue;
						dump << "conq " << k.tag;
						for(auto const& [p, v] : k.ai_wanted) dump << " " << data.catalog.province_profiles[p].original_id << ":" << v;
						for(auto const& [p, v] : k.ai_scored) dump << " " << data.catalog.province_profiles[p].original_id << ":" << v;
						dump << "\n";
					}
					// decision TAG key: the AI's decisions, in the order taken.
					for(auto const& [who, index] : data.catalog.decisions_taken)
						if(who < data.catalog.countries.size() && index < data.catalog.decisions.size())
							dump << "decision " << data.catalog.countries[who].tag << " " << data.catalog.decisions[index].key << "\n";
					// gov TAG used capacity: for the save's used_governing_capacity.
					for(unsigned id = 1; id < data.catalog.countries.size(); ++id)
						if(data.catalog.countries[id].owned)
						{
							dump << "gp " << data.catalog.countries[id].tag << " " << preview_great_power_score(data.catalog, id) << "\n";
							{
								auto const& k = data.catalog.countries[id];
								dump << "vals " << k.tag << " religion=" << k.religion_key << " mercantilism=" << k.mercantilism << " republican_tradition=" << k.republican_tradition << " devotion=" << k.devotion << " legitimacy=" << k.legitimacy << " stability=" << k.stability << " liberty=" << k.liberty_desire << " prestige=" << k.prestige
									<< " horde_unity=" << k.horde_unity << " meritocracy=" << k.meritocracy << " absolutism=" << k.absolutism << " navy_tradition=" << k.navy_tradition
									<< " papal_influence=" << k.papal_influence << " piety=" << k.piety << " church_power=" << k.church_power << " army_professionalism=" << k.army_professionalism
									<< " tolerance=" << k.tolerance[0] << "/" << k.tolerance[1] << "/" << k.tolerance[2] << " tolerance_mod=" << preview_country_modifier(k, "tolerance_own")
									<< "/" << preview_country_modifier(k, "tolerance_heretic") << "/" << preview_country_modifier(k, "tolerance_heathen") << "\n";
							}
							dump << "gov " << data.catalog.countries[id].tag << " " << preview_governing_used(data.catalog, id) << " " << preview_governing_capacity(data.catalog.countries[id]);
							for(auto const& r : data.catalog.countries[id].reform_keys) dump << " " << r;
							dump << "\n";
						}
					// split <node> <share per outgoing link>: for the save's steer_power entries.
					for(size_t n = 1; n < data.catalog.trade_node_split.size() && n < data.catalog.trade_node_names.size(); ++n) {
						dump << "split " << simple_fs::native_to_utf8(data.catalog.trade_node_names[n]);
						for(const auto share : data.catalog.trade_node_split[n]) dump << " " << share;
						dump << "\n";
					}
					for(size_t n = 1; n < data.catalog.trade_node_power.size() && n < data.catalog.trade_node_names.size(); ++n)
						for(auto const& [c, power] : data.catalog.trade_node_power[n])
							if(c < data.catalog.countries.size())
								dump << "np " << simple_fs::native_to_utf8(data.catalog.trade_node_names[n]) << " " << data.catalog.countries[c].tag << " " << power << "\n";
				}
				// MERCATOR_OPINION_DUMP=1: every owned pair's opinion range (holder, other, low, high), for the save's opinion_cache.
				if(GetEnvironmentVariableA("MERCATOR_OPINION_DUMP", tag, sizeof(tag)))
					for(unsigned a = 1; a < data.catalog.countries.size(); ++a)
						if(data.catalog.countries[a].owned)
							for(unsigned b = 1; b < data.catalog.countries.size(); ++b)
								if(b != a && data.catalog.countries[b].owned)
									if(const auto r = preview_opinion_range(data.catalog, a, b))
										dump << "op " << data.catalog.countries[a].tag << " " << data.catalog.countries[b].tag << " " << r->first << " " << r->second << "\n";
				if(GetEnvironmentVariableA("MERCATOR_PROVINCE_DUMP", tag, sizeof(tag)) && std::string_view(tag) == "ALL")
					for(auto const& c : data.catalog.countries)
						if(c.owned && (!c.factions.empty() || !c.ai_personality.empty())) {
							dump << "faction " << c.tag << " " << (c.ai_personality.empty() ? "-" : c.ai_personality);
							for(auto const& [key, influence] : c.factions) dump << " " << key << "=" << influence;
							dump << "\n";
						}
				// Each country's granted estate privileges, for the save's granted_privileges.
				if(GetEnvironmentVariableA("MERCATOR_PROVINCE_DUMP", tag, sizeof(tag)) && std::string_view(tag) == "ALL")
					for(auto const& c : data.catalog.countries)
						if(c.owned) {
							dump << "privileges " << c.tag;
							for(auto const& key : c.privilege_keys) dump << " " << key;
							for(auto const& [key, day] : c.privilege_granted)
								if(std::ranges::find(c.privilege_keys, key) == c.privilege_keys.end()) dump << " +" << key;
							dump << "\n";
							// estates TAG key:loyalty:influence:land ..., for the save's estate blocks (loyalty, territory).
							dump << "estates " << c.tag;
							for(size_t e = 0; e < c.estate_keys.size(); ++e)
								dump << " " << c.estate_keys[e] << ":" << (e < c.estate_loyalty.size() ? c.estate_loyalty[e] : -1.0) << ":"
									<< (e < c.estate_influence.size() ? c.estate_influence[e] : -1.0) << ":" << (e < c.estate_land.size() ? c.estate_land[e] : -1.0);
							dump << "\n";
						}
				if(GetEnvironmentVariableA("MERCATOR_PROVINCE_DUMP", tag, sizeof(tag)) && std::string_view(tag) == "ALL")
					for(size_t p = 1; p < data.catalog.owners.size() && p < data.catalog.province_profiles.size(); ++p)
						if(const auto owner = data.catalog.owners[p]; owner && owner < data.catalog.countries.size()) {
							const auto u = preview_province_unrest(data.catalog, uint16_t(p));
							dump << "unrest " << data.catalog.province_profiles[p].original_id << " " << data.catalog.countries[owner].tag << " autonomy="
								<< data.catalog.province_profiles[p].local_autonomy << " total=" << u.total << " local=" << u.local << " national=" << u.national
								<< " culture=" << u.culture << " religion=" << u.religion << " separatism=" << u.separatism << " tp=" << preview_province_trade_power(data.catalog, uint16_t(p))
								<< " goods=" << data.catalog.province_profiles[p].goods_key << " tv=" << (p < data.catalog.province_trade_value.size() ? data.catalog.province_trade_value[p] : 0.0)
								<< " node=" << data.catalog.province_profiles[p].trade_node_index
								<< " devastation=" << (p < data.catalog.province_devastation.size() ? data.catalog.province_devastation[p] : 0.0)
								<< " tax=" << (p < data.catalog.province_tax.size() ? data.catalog.province_tax[p] : 0.0)
								<< " localtax=" << (p < data.catalog.province_local_tax.size() ? data.catalog.province_local_tax[p] : 0.0) << "\n";
						}
				if(GetEnvironmentVariableA("MERCATOR_PROVINCE_DUMP", tag, sizeof(tag)))
					if(const auto who = data.catalog.tag_index.find(tag); who != data.catalog.tag_index.end()) {
						auto const& k = data.catalog.countries[who->second];
						for(auto const& [key, value] : k.start_modifiers) if(value != 0) dump << "modifier " << key << " " << value << "\n";
						for(auto const& [key, value] : k.estate_modifier_applied) if(value != 0) dump << "estate_modifier " << key << " " << value << "\n";
						for(size_t e = 0; e < k.estate_keys.size(); ++e)
							dump << "estate " << k.estate_keys[e] << " loyalty=" << (e < k.estate_loyalty.size() ? k.estate_loyalty[e] : -1.0)
								<< " influence=" << (e < k.estate_influence.size() ? k.estate_influence[e] : -1.0) << "\n";
						for(size_t p = 1; p < data.catalog.owners.size(); ++p)
							if(data.catalog.owners[p] == who->second)
								dump << "province " << data.catalog.province_profiles[p].original_id << " goods=" << data.catalog.province_profiles[p].goods_key
									<< " raw=" << data.catalog.province_raw_goods[p] << " price=" << data.catalog.province_profiles[p].goods_base_price
									<< " local_eff=" << data.catalog.province_local_efficiency[p] << " local_goods=" << data.catalog.province_local_goods[p]
									<< " production=" << data.catalog.province_production[p] << " tax=" << data.catalog.province_tax[p] << " autonomy=" << data.catalog.province_profiles[p].local_autonomy << "\n";
						}
			}
		}
		// MERCATOR_ARMY_STUDY=<EU4 province id> (interface mode): a close frame of that province's army position with the
		// starting armies drawn, written to the output path, then the run ends. MERCATOR_ARMY_STATE sets every army's
		// activity (idle, walk, attack, retreat) and MERCATOR_ARMY_ZOOM the zoom (28).
		if(frontend_ui && verify && GetEnvironmentVariableW(L"MERCATOR_ARMY_STUDY", nullptr, 0) > 1) {
			wchar_t value[32]{};
			GetEnvironmentVariableW(L"MERCATOR_ARMY_STUDY", value, 32);
			const auto original = unsigned(std::wcstoul(value, nullptr, 10));
			auto const& catalog = data.catalog;
			uint16_t compact = 0;
			for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
				if(catalog.province_profiles[p].original_id == original) compact = uint16_t(p);
			if(!compact || compact >= catalog.army_positions.size() || catalog.army_positions[compact].x < 0.f)
				throw std::runtime_error("Army study province has no army position");
			wchar_t state_text[16]{};
			if(GetEnvironmentVariableW(L"MERCATOR_ARMY_STATE", state_text, 16) > 0) {
				const std::wstring_view wanted(state_text);
				const auto activity = wanted == L"walk" ? preview_army::activity::moving : wanted == L"attack" ? preview_army::activity::fighting :
					wanted == L"retreat" ? preview_army::activity::retreating : preview_army::activity::idle;
				for(auto& army : data.catalog.armies) army.state = activity;
			}
			// MERCATOR_PARITY_SIZE=WxH renders at that size and 96 DPI (EU4's interface scale 1), to compare with live captures.
			parity_framebuffer study_target;
			if(const auto size = parity_capture_size()) {
				study_target.resize(view, *size);
				view.frontend.resize(view.width, view.height, 96);
			}
			wchar_t zoom_text[16]{};
			view.state.map_state.zoom = GetEnvironmentVariableW(L"MERCATOR_ARMY_ZOOM", zoom_text, 16) > 0 ? std::wcstof(zoom_text, nullptr) : 28.f;
			view.sites = view.show_models = true;
			view.pin_anchor(catalog.army_positions[compact], {view.width * .5f, view.height * .5f});
			view.set_visual_time(std::chrono::milliseconds(800));
			view.draw();
			view.capture(output);
			// MERCATOR_ARMY_SELECT=1: the study province selected, at the selection glow's low and high points (EU4's
			// GLOW_AMOUNT 0.8 + 0.15 sin(2.5 t)), written as <name>-glow-low and -glow-high.
			if(GetEnvironmentVariableW(L"MERCATOR_ARMY_SELECT", nullptr, 0) > 1) {
				view.selected = compact;
				view.state.map_state.set_selected_province(province::from_map_id(compact));
				for(const auto& [suffix, ms] : {std::pair{"-glow-low", 1885}, std::pair{"-glow-high", 628}}) {
					auto path = output;
					path.replace_filename(output.stem().string() + suffix + output.extension().string());
					view.set_visual_time(std::chrono::milliseconds(ms));
					view.frontend.invalidate();
					view.draw();
					view.capture(path);
				}
				view.selected = 0;
				view.state.map_state.set_selected_province(province::from_map_id(0));
			}
			std::ofstream study_report(report);
			study_report << "army_study=" << original << " armies=" << catalog.armies.size() << "\n";
			if(const unsigned owner = compact < catalog.owners.size() ? catalog.owners[compact] : 0u) {
				auto const& c = catalog.countries[owner];
				study_report << "monarch_power=" << c.military.power[0] << "," << c.military.power[1] << "," << c.military.power[2] <<
					" ruler_skills=" << c.ruler_skills[0] << "," << c.ruler_skills[1] << "," << c.ruler_skills[2] << "\n";
				study_report << "supply_tooltip=" << simple_fs::native_to_utf8(preview_supply_breakdown(catalog, compact, owner)) << "\n";

			}
			// MERCATOR_COUNTRY_DUMP=1: every country's start-date values, next to the output as <name>-countries.tsv, for
			// comparing with a save.
			if(GetEnvironmentVariableW(L"MERCATOR_COUNTRY_DUMP", nullptr, 0) > 1) {
				auto path = output;
				path.replace_filename(output.stem().string() + "-countries.tsv");
				std::ofstream dump(path);
				{
					size_t inland = 0, sea_neighbors = 0;
					for(size_t p = 1; p < catalog.province_profiles.size(); ++p) {
						inland += catalog.province_profiles[p].inland_sea;
						if(p < catalog.neighbors.size())
							for(const auto q : catalog.neighbors[p]) sea_neighbors += catalog.province_profiles[q].kind == preview_province_kind::sea;
					}
					study_report << "inland_sea_zones=" << inland << " sea_neighbor_links=" << sea_neighbors << "\n";
				}
				{
					auto estates_path = output;
					estates_path.replace_filename(output.stem().string() + "-estates.tsv");
					std::ofstream estates_dump(estates_path);
					estates_dump << "tag\tknown\tcrown\testate\tinfluence\tland\n";
					for(size_t id = 1; id < catalog.countries.size(); ++id) {
						auto const& c = catalog.countries[id];
						for(size_t e = 0; e < c.estates.size() && e < c.estate_land.size(); ++e)
							estates_dump << c.tag << '\t' << c.estate_influence_known << '\t' << c.crown_land << '\t' << simple_fs::native_to_utf8(c.estates[e].first) <<
								'\t' << c.estate_influence[e] << '\t' << c.estate_land[e] << '\n';
					}
				}
				dump << "tag\tland\tnaval\tfort\tstate\tdiplomats\tmerchants\tmissionaries\tcolonists\tadm\tdip\tmil\tprestige\ttreasury\tland_fl\tnaval_fl\tports\tinfantry\tcavalry\tartillery\theavy_ship\tlight_ship\tgalley\ttransport\ttrade\tcapital_warscore\ttax\toverextension\tmercantilism\trepublican_tradition\thorde_unity\tpiety\tarmy_professionalism\tinstitutions\n";
				const auto trade = preview_compute_trade(catalog);
				for(size_t id = 1; id < catalog.countries.size(); ++id) {
					auto const& c = catalog.countries[id];
					if(!c.economy.known) continue;
					dump << c.tag << '\t' << preview_land_upkeep(catalog, unsigned(id)) << '\t' << preview_naval_upkeep(catalog, unsigned(id)) << '\t' <<
						preview_fort_upkeep(catalog, unsigned(id)) << '\t' << preview_state_upkeep(catalog, unsigned(id), 5632.f) << '\t' <<
						c.diplomats << '\t' << c.merchants << '\t' << c.missionaries << '\t' << c.colonists << '\t' <<
						c.military.power[0] << '\t' << c.military.power[1] << '\t' << c.military.power[2] << '\t' << c.prestige << '\t' <<
						c.military.treasury << '\t' << c.economy.land_force_limit << '\t' << c.economy.naval_force_limit << '\t';
					unsigned ports = 0;
					for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
						ports += catalog.owners[p] == id && catalog.province_profiles[p].coastal;
					std::map<std::string, unsigned> kinds;
					for(auto const& army : catalog.armies)
						if(army.owner == id) for(auto const& unit : army.units) ++kinds[catalog.unit_types[unit.type].kind];
					dump << ports << '\t' << kinds["infantry"] << '\t' << kinds["cavalry"] << '\t' << kinds["artillery"] << '\t' << kinds["heavy_ship"] << '\t' <<
						kinds["light_ship"] << '\t' << kinds["galley"] << '\t' << kinds["transport"] << '\t' << trade.income[id] << '\t' << preview_province_war_score(catalog, c.capital) << '\t' << c.economy.monthly_tax << '\t';
					dump << c.overextension << '\t' << c.mercantilism << '\t' << c.republican_tradition << '\t' << c.horde_unity << '\t' << c.piety << '\t' << c.army_professionalism << '\t';
					for(auto const& institution : c.institutions) dump << institution << ' ';
					dump << '\n';
				}
			}
			// Distances (map texels between army positions) from the study province to listed provinces, for calibrating
			// movement against EU4's arrival dates: MERCATOR_ARMY_DISTANCES=186,4388,185.
			if(wchar_t list[256]{}; GetEnvironmentVariableW(L"MERCATOR_ARMY_DISTANCES", list, 256) > 0) {
				data.catalog.winter_season = true; // the live tooltips were read in February
				for(wchar_t* at = list; *at;) {
					const auto id = unsigned(std::wcstoul(at, &at, 10));
					if(!id) break;
					while(*at == L',') ++at;
					for(size_t p = 1; p < catalog.province_profiles.size(); ++p)
						if(catalog.province_profiles[p].original_id == id) {
							const auto path = preview_find_path(catalog, compact, uint16_t(p), false, view.map_size_texels());
							float total = 0;
							uint16_t from = compact;
							for(const auto step : path) { total += preview_province_distance(catalog, from, step, view.map_size_texels()); from = step; }
							study_report << "distance_to=" << id << " steps=" << path.size() << " texels=" << total << " days=" << (path.empty() ? 0.f : preview_step_days(catalog, compact, path.front(), view.map_size_texels())) <<
								" supply=" << preview_supply_limit(catalog, uint16_t(p), catalog.owners[compact]) << std::endl;
						}
				}
			}
			// MERCATOR_ARMY_PANEL=1: also the troop panel, the military ledger, a march and a battle, each written next
			// to the output as <name>-panel, -ledger, -march, -battle and -after.
			if(GetEnvironmentVariableW(L"MERCATOR_ARMY_PANEL", nullptr, 0) > 1) {
				const auto sibling = [&](char const* suffix) {
					auto path = output;
					path.replace_filename(output.stem().string() + suffix + output.extension().string());
					return path;
				};
				const auto snap = [&](char const* suffix, int ms) {
					view.set_visual_time(std::chrono::milliseconds(ms));
					view.frontend.invalidate();
					view.draw();
					view.capture(sibling(suffix));
				};
				const unsigned owner = compact < catalog.owners.size() ? catalog.owners[compact] : 0;
				int own_army = -1;
				for(size_t i = 0; i < catalog.armies.size(); ++i)
					if(catalog.armies[i].owner == owner && !catalog.armies[i].navy && !catalog.armies[i].units.empty()) {
						if(own_army < 0 || catalog.armies[i].location == compact) own_army = int(i);
					}
				if(!owner || own_army < 0) throw std::runtime_error("Army study province's owner has no army");
				for(auto& army : data.catalog.armies) army.state = preview_army::activity::idle;
				view.choose_country(owner, false);
				view.frontend.enter_campaign(owner);
				view.selected_army = own_army;
				view.frontend.selected_army = own_army;
				view.frontend.invalidate();
				snap("-panel", 900);
				// The parliament window (MERCATOR_PARLIAMENT_STUDY=1): -parliament (open), -parliament-issues (Start Debate's
				// issue list) and -parliament-debate (a debate on the first issue), with the state written to the report.
				if(GetEnvironmentVariableW(L"MERCATOR_PARLIAMENT_STUDY", nullptr, 0) > 1 && view.frontend.playing_country()) {
					const auto me = unsigned(view.frontend.playing_country());
					view.selected_army = view.frontend.selected_army = -1;
					view.activate_ui({preview_ui_action::reform_open, 0});
					snap("-reform-view", 900); // the government reform view with its parliament button
					view.selected_army = view.frontend.selected_army = own_army;
					view.activate_ui({preview_ui_action::parliament_open});
					snap("-parliament", 900);
					view.activate_ui({preview_ui_action::parliament_start});
					snap("-parliament-issues", 900);
					auto const& parliament = data.catalog.parliaments[me];
					study_report << "parliament open=" << view.frontend.parliament_open << " seats=" << preview_parliament_seats(data.catalog, me).size()
						<< " offered=" << parliament.offered.size() << ":";
					for(auto const& key : parliament.offered) study_report << " " << key;
					study_report << "\n";
					if(!view.frontend.parliament_issue_rows.empty()) {
						view.activate_ui({preview_ui_action::parliament_issue, 1});
						int backing = 0;
						for(auto const& [seat, backs] : parliament.backing) backing += backs;
						study_report << "parliament debate=" << parliament.issue << " backing=" << backing << "/" << parliament.backing.size()
							<< " win=" << preview_parliament_chance_to_win(parliament) << " end_day=" << preview_parliament_debate_end(data.catalog, me, parliament)
							<< " end_chance=" << preview_parliament_chance_to_end(data.catalog, me) << std::endl;
						snap("-parliament-debate", 900);
						// Bribes: each seat's, then the first opposing seat bribed (its power paid, the seat now backing).
						for(size_t k = 0; k < parliament.backing.size(); ++k)
							std::fprintf(stderr, "parliament seat %u backs=%d bribe=%s\n", unsigned(parliament.backing[k].first), int(parliament.backing[k].second),
								k < parliament.bribes.size() && parliament.bribes[k] >= 0 ? data.catalog.parliament_bribes[size_t(parliament.bribes[k])].key.c_str() : "-");
						for(size_t k = 0; k < parliament.backing.size(); ++k)
							if(!parliament.backing[k].second && k < parliament.bribes.size() && parliament.bribes[k] >= 0) {
								const auto text = preview_parliament_bribe_text(data.catalog, me, parliament.bribes[k], data.catalog.province_name(parliament.backing[k].first));
								std::fprintf(stderr, "parliament bribe tooltip: %s\n", simple_fs::native_to_utf8(text).c_str());
								auto const& power = data.catalog.countries[me].military.power;
								const double before[3]{power[0], power[1], power[2]};
								const auto treasury = data.catalog.countries[me].military.treasury;
								view.activate_ui({preview_ui_action::parliament_bribe, unsigned(parliament.backing[k].first)});
								std::fprintf(stderr, "parliament bribed seat %u: backs=%d power %.0f/%.0f/%.0f -> %.0f/%.0f/%.0f treasury %.1f -> %.1f win=%d\n",
									unsigned(parliament.backing[k].first), int(parliament.backing[k].second), before[0], before[1], before[2], power[0], power[1], power[2],
									treasury, data.catalog.countries[me].military.treasury, preview_parliament_chance_to_win(parliament));
								snap("-parliament-bribed", 900);
								break;
							}
						// Reset: the debate drops, a second reset waits PARLIAMENT_RESET_COOLDOWN years.
						view.activate_ui({preview_ui_action::parliament_reset});
						const bool can_start = preview_parliament_can_start(data.catalog, parliament);
						view.activate_ui({preview_ui_action::parliament_issue, 1});
						std::fprintf(stderr, "parliament reset: issue='%s' reset_until=%d today=%d can_start=%d can_reset_again=%d\n", parliament.issue.c_str(),
							parliament.reset_until, int(data.catalog.today), int(can_start), int(preview_parliament_can_reset(data.catalog, parliament)));
						snap("-parliament-reset", 900);
					}
					view.activate_ui({preview_ui_action::parliament_close});
				}
				// Reorganizing (reorg_open from the unit panel): the window with the army and a new unit, after one regiment and
				// then every infantry regiment moved across (-reorg); the armies are restored after.
				{
					const auto saved_armies = data.catalog.armies;
					view.activate_ui({preview_ui_action::reorg_open, 0});
					view.activate_ui({preview_ui_action::reorg_move, 1});
					view.activate_ui({preview_ui_action::reorg_kind, 1});
					view.activate_ui({preview_ui_action::reorg_move, 1001});
					const int right = view.frontend.reorg_right;
					study_report << "reorg open=" << view.frontend.reorg_open << " left=" << catalog.armies[size_t(own_army)].units.size() << " right="
						<< (right >= 0 ? catalog.armies[size_t(right)].units.size() : 0) << " of " << saved_armies[size_t(own_army)].units.size() << "\n";
					snap("-reorg", 905);
					view.activate_ui({preview_ui_action::reorg_close});
					data.catalog.armies = saved_armies;
					view.frontend.invalidate();
				}
				// Clicking: beside the soldier selects the province it stands in; on its counter, the army. A drag box
				// around it selects it (-box shows the box mid-drag).
				{
					const auto point = view.army_screen_point(catalog.armies[size_t(own_army)]);
					if(!point) throw std::runtime_error("The study army is off screen");
					const float ppt = view.camera_pose().pixels_per_texel;
					const int beside_x = point->x + int(std::lround(2.5f * ppt)), beside_y = point->y - int(std::lround(2.f * ppt));
					view.select(beside_x, beside_y);
					const bool province_click = view.selected_army < 0 && view.selected == compact;
					const bool province_window_opened = view.frontend.province_open();
					view.select(point->x, point->y + view.controls.scale(16));
					const bool counter_click = view.selected_army == own_army && !view.frontend.province_open();
					study_report << "province_window_opened=" << province_window_opened << " closed_by_army_select=" << !view.frontend.province_open() << std::endl;
					view.box_start = POINT{point->x - view.controls.scale(120), point->y - view.controls.scale(160)};
					view.box_end = POINT{point->x + view.controls.scale(120), point->y + view.controls.scale(60)};
					view.boxing = true;
					snap("-box", 920);
					view.boxing = false;
					view.select_box(*view.box_start, view.box_end);
					view.box_start.reset();
					const bool box_select = std::ranges::find(view.selected_armies, own_army) != view.selected_armies.end();
					study_report << "province_click=" << province_click << " counter_click=" << counter_click << " box_select=" << box_select <<
						" box_armies=" << view.selected_armies.size() << " select_sound=" << view.last_unit_sound << std::endl;
					if(!province_click || !counter_click || !box_select) throw std::runtime_error("Army or province selection by click or box failed");
					view.selected_army = own_army;
					view.selected_armies = {own_army};
					view.frontend.selected_army = own_army;
					view.frontend.selected_count = 1;
				}
				view.frontend.selected_army = -1;
				view.frontend.toggle_named("ledger");
				view.frontend.toggle_named("ledger_military_switch");
				snap("-ledger", 950);
				view.frontend.toggle_named("ledger_military_switch");
				view.frontend.toggle_named("ledger");
				view.frontend.selected_army = own_army;
				// Recruiting: the province window of the army's province, the recruit chooser and one infantry regiment.
				{
					view.selected = compact;
					state.map_state.set_selected_province(province::from_map_id(compact));
					view.frontend.selected_army = -1;
					view.frontend.show_province();
					view.frontend.toggle_named("recruit_chooser");
					const auto before = catalog.recruitments.size();
					view.activate_ui({preview_ui_action::recruit, 1});
					if(catalog.recruitments.size() != before + 1) throw std::runtime_error("Recruiting in the army study failed");
					snap("-recruit", 1000);
					// The Military and Economy pages with the values the start economy and military compute.
					view.frontend.open_management(preview_management_page::military);
					snap("-military-page", 1010);
					view.frontend.open_management(preview_management_page::economy);
					snap("-economy-page", 1020);
					{
						// Root out corruption: the player at corruption 10 with the slider raised to 100% by the buttons,
						// one month (preview_corruption_month), the economy page drawn; restored.
						const auto player_id = view.frontend.playing_country();
						const auto saved_nation = catalog.countries[player_id];
						auto& pc = data.catalog.countries[player_id];
						pc.corruption = 10;
						for(int k = 0; k < 10; ++k) view.activate_ui({preview_ui_action::root_out, 1});
						const double treasury0 = pc.military.treasury;
						preview_corruption_month(data.catalog);
						study_report << "root_out slider=" << pc.root_out_slider << " used=" << pc.root_out_applied << " corruption=10->" << pc.corruption
							<< " cost=" << (treasury0 - pc.military.treasury) << " adjusted_development=" << preview_autonomy_adjusted_development(catalog, unsigned(player_id)) << "\n";
						{
							// Army maintenance at 50% (five presses down): upkeep and maximum morale.
							const double upkeep0 = preview_land_upkeep(catalog, unsigned(player_id)), morale0 = preview_max_morale(pc, false);
							for(int k = 0; k < 5; ++k) view.activate_ui({preview_ui_action::maintenance, 0});
							study_report << "army_maintenance slider=" << pc.land_maintenance << " upkeep=" << upkeep0 << "->" << preview_land_upkeep(catalog, unsigned(player_id))
								<< " max_morale=" << morale0 << "->" << preview_max_morale(pc, false) << "\n";
						}
						view.frontend.invalidate();
						snap("-root-out", 1021);
						data.catalog.countries[player_id] = saved_nation;
						view.frontend.invalidate();
					}
					view.frontend.open_management(preview_management_page::trade);
					snap("-trade-page", 1030);
					view.frontend.show_province();
					// The area tab of the army's province (EU4's state view: name, income, governing capacity, provinces).
					preview_start_institutions(data.catalog); // the start's states, as the first day registers them
					view.activate_ui({preview_ui_action::area_view, 1});
					{
						auto const& area_key = catalog.province_profiles[compact].area_key;
						study_report << "area_view area=" << area_key << " region=" << preview_area_company_region(catalog, area_key)
							<< " state=" << catalog.states.contains(area_key + "|" + std::to_string(catalog.owners[compact])) << "\n";
					}
					snap("-area-view", 1035);
					view.activate_ui({preview_ui_action::state_sort, 4}); // development, then again: highest first
					view.activate_ui({preview_ui_action::state_sort, 4});
					snap("-area-sorted", 1036);
					view.frontend.state_sort_column = 0;
					view.activate_ui({preview_ui_action::area_view, 0});
					view.frontend.toggle_named("recruit_chooser");
					{
						// The trade company button: a West African province (1112) handed to the player, its province window
						// before (-trade-company) and after adding it (-trade-company-joined).
						uint16_t tc = 0;
						for(size_t p = 1; p < catalog.province_profiles.size() && !tc; ++p) if(catalog.province_profiles[p].original_id == 1112) tc = uint16_t(p);
						if(tc) {
							const auto old_owner = catalog.owners[tc];
							const auto saved_governing = catalog.province_governing_local;
							const auto saved_naval = catalog.province_naval_forcelimit;
							const auto player = unsigned(view.frontend.playing_country());
							view.set_province_ownership(tc, player, player);
							view.selected = tc;
							state.map_state.set_selected_province(province::from_map_id(tc));
							view.frontend.show_province();
							snap("-trade-company", 1040);
							view.activate_ui({preview_ui_action::add_trade_company, 0});
							study_report << "trade_company_ui joined=" << (tc < catalog.in_trade_company.size() && catalog.in_trade_company[tc]) << "\n";
							snap("-trade-company-joined", 1050);
							{ // The area tab with the investment view, before and after a company warehouse (Dharma on for the study).
								const auto saved_dlcs = data.catalog.active_dlcs;
								const double saved_treasury = data.catalog.countries[player].military.treasury;
								data.catalog.active_dlcs.push_back("Dharma");
								data.catalog.countries[player].military.treasury = 5000;
								view.activate_ui({preview_ui_action::area_view, 1});
								snap("-area-investments", 1052);
								size_t warehouse_slot = 0;
								for(size_t s = 0; s < view.frontend.investment_slots.size(); ++s)
									if(view.frontend.investment_slots[s] < catalog.trade_investments.size() && catalog.trade_investments[view.frontend.investment_slots[s]].key == "company_warehouse") warehouse_slot = s + 1;
								view.activate_ui({preview_ui_action::invest, unsigned(warehouse_slot)});
								study_report << "investment_ui slot=" << warehouse_slot << " held=" << catalog.investments_made.size()
									<< " treasury=" << catalog.countries[player].military.treasury << "\n";
								snap("-area-invested", 1054);
								for(auto const& m : data.catalog.investments_made) preview_remove_country_modifier(data.catalog, m.country, "trade_investment_" + catalog.trade_investments[m.def].key);
								data.catalog.investments_made.clear();
								preview_update_investment_modifiers(data.catalog);
								data.catalog.active_dlcs = saved_dlcs;
								data.catalog.countries[player].military.treasury = saved_treasury;
								view.activate_ui({preview_ui_action::area_view, 0});
							}
							data.catalog.in_trade_company.assign(catalog.in_trade_company.size(), false);
							data.catalog.province_governing_local = saved_governing;
							data.catalog.province_naval_forcelimit = saved_naval;
							view.set_province_ownership(tc, old_owner, old_owner);
							view.selected = compact;
							state.map_state.set_selected_province(province::from_map_id(compact));
							view.frontend.show_province();
						}
					}
					view.frontend.close_province();
					const auto units_before = catalog.armies[size_t(own_army)].units.size();
					for(int day = 0; day < 60; ++day) preview_advance_military_day(data.catalog, view.military_dice, view.map_size_texels());
					study_report << "recruited=" << (catalog.armies[size_t(own_army)].units.size() - units_before) << " queue=" << catalog.recruitments.size() << std::endl;
					view.frontend.selected_army = own_army;
				}
				// Diplomatic actions from the diplomacy view (MERCATOR_DIPLO_STUDY=1): the player's offers to Castile through the
				// action rows (preview_ui_action::diplomatic_action), each answer written to the report.
				if(GetEnvironmentVariableW(L"MERCATOR_DIPLO_STUDY", nullptr, 0) > 1 && view.frontend.playing_country()) {
					const auto castile = unsigned(std::ranges::find(catalog.countries, std::string("CAS"), &preview_country::tag) - catalog.countries.begin());
					view.frontend.open_diplomacy(castile);
					for(const std::string_view key : {"HINT_IMPROVERELATIONS_TITLE", "ROYALMARRIAGETITLE", "ALLIANCETITLE", "ALLIANCETITLE", "BUILDSPYNETWORKTITLE", "SENDGIFTTITLE"}) {
						const auto found = std::ranges::find(catalog.diplomatic_actions, key, &preview_diplomatic_action::key);
						const auto index = unsigned(found - catalog.diplomatic_actions.begin()) + 1;
						view.activate_ui({preview_ui_action::diplomatic_action, index});
						study_report << "diplo " << key << "=" << simple_fs::native_to_utf8(view.frontend.diplomacy_message) << "\n";
					}
					auto const& me = catalog.countries[view.frontend.playing_country()];
					{
						view.frontend.invalidate();
						view.draw();
						const auto click = catalog.sounds.find("click");
						std::error_code missing;
						study_report << "sounds loaded=" << catalog.sounds.size() << " click_file=" << (click != catalog.sounds.end() && std::filesystem::is_regular_file(click->second.path, missing))
							<< " buttons=" << view.frontend.sounded_buttons() << " declare_war_sound=" << view.frontend.click_sound_of({preview_ui_action::declare_war, 0})
							<< " diplomatic_action_sound=" << view.frontend.click_sound_of({preview_ui_action::diplomatic_action, 1}) << "\n";
					}
					study_report << "diplo allies=" << me.allies.size() << " marriages=" << me.royal_marriages.size() << " improving=" << me.improving.size()
						<< " spying=" << me.spying.size() << "\n";
				}
				// Declare War from the diplomacy view (MERCATOR_DECLARE_STUDY=1): refused on the first day, accepted after 31.
				if(GetEnvironmentVariableW(L"MERCATOR_DECLARE_STUDY", nullptr, 0) > 1 && view.frontend.playing_country()) {
					const auto castile = unsigned(std::ranges::find(catalog.countries, std::string("CAS"), &preview_country::tag) - catalog.countries.begin());
					view.frontend.open_diplomacy(castile);
					const auto wars_before = catalog.wars.size();
					view.refresh_state_sounds();
					view.last_state_sound.clear();
					view.activate_ui({preview_ui_action::declare_war, 0});
					study_report << "declare_day0=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << "\n";
					view.state.current_date = sys::date(preview_day(view.state.current_date.value + 30));
					view.activate_ui({preview_ui_action::declare_war, 0}); // opens the declare war dialog
					study_report << "declare_dialog=" << (view.frontend.declare_war_target == castile) << " cbs=" << view.frontend.declare_war_cbs.size()
						<< " allies=" << view.frontend.declare_war_allies.size() << " enemies=" << view.frontend.declare_war_enemies.size() << "\n";
					view.activate_ui({preview_ui_action::declare_war_confirm, 0});
					view.refresh_state_sounds();
					study_report << "declare_day31=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << " wars=" << (catalog.wars.size() - wars_before)
						<< " sound=" << view.last_state_sound << "\n";
					view.last_state_sound.clear();
					view.activate_ui({preview_ui_action::declare_war, 0});
					study_report << "declare_again=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << "\n";
					// Peace: the player's side holds all of Castile, so war score reaches 100 and the demands are enforced.
					{
						const auto player_id = view.frontend.playing_country();
						size_t castile_before = 0, player_before = 0, castile_after = 0, player_after = 0;
						for(size_t p = 1; p < data.catalog.owners.size(); ++p) {
							castile_before += data.catalog.owners[p] == castile;
							player_before += data.catalog.owners[p] == player_id;
							if(data.catalog.owners[p] == castile) data.catalog.controllers[p] = player_id;
						}
						view.frontend.invalidate();
						{
							// Zoomed out over Castile, with the dearest province unticked, so both row states and the map colours show.
							const auto zoom_before = view.state.map_state.zoom;
							const auto castile_capital = data.catalog.countries[castile].capital;
							view.state.map_state.zoom = 4.5f;
							if(castile_capital < data.catalog.army_positions.size() && data.catalog.army_positions[castile_capital].x >= 0.f)
								view.pin_anchor(data.catalog.army_positions[castile_capital], {view.width * .6f, view.height * .45f});
							view.draw();
							const auto kept = view.frontend.peace_selected;
							if(!view.frontend.peace_selected.empty()) view.frontend.peace_selected.erase(view.frontend.peace_selected.begin());
							view.frontend.invalidate();
							snap("-peace", 1200); // the peace window with Castile occupied
							{
								double ae = 0;
								std::string per;
								for(const auto p : view.frontend.peace_selected) {
									const double one = preview_peace_province_ae(data.catalog, p, unsigned(view.frontend.playing_country()));
									ae += one;
									auto const& d = data.catalog.province_profiles[p].development;
									per += std::to_string(d[0] + d[1] + d[2]) + ":" + std::to_string(one) + " ";
								}
								study_report << "peace_window ae=" << ae << " provinces=" << view.frontend.peace_selected.size() << " dev:ae " << per << "\n";
							}
							view.frontend.peace_selected = kept;
							view.state.map_state.zoom = zoom_before;
						}
						view.activate_ui({preview_ui_action::declare_war, 0});
						study_report << "peace_short_of_dip=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << "\n";
						data.catalog.countries[player_id].military.power[1] += 300.0;
						const double dip_before = data.catalog.countries[player_id].military.power[1];
						const double tax_before_peace = data.catalog.countries[player_id].economy.monthly_tax, castile_tax_before = data.catalog.countries[castile].economy.monthly_tax;
						view.activate_ui({preview_ui_action::peace_gold_more, 0});
						const double treasury_player = data.catalog.countries[player_id].military.treasury, treasury_castile = data.catalog.countries[castile].military.treasury;
						const double loan = preview_loan_size(data.catalog, castile);
						view.activate_ui({preview_ui_action::declare_war, 0});
						for(size_t p = 1; p < data.catalog.owners.size(); ++p) {
							castile_after += data.catalog.owners[p] == castile;
							player_after += data.catalog.owners[p] == player_id;
						}
						study_report << "peace=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << " castile_provinces=" << castile_before << "->" <<
							castile_after << " player_provinces=" << player_before << "->" << player_after << " wars_left=" << (catalog.wars.size() - wars_before) << "\n";
						view.activate_ui({preview_ui_action::declare_war, 0});
						view.refresh_state_sounds();
						study_report << "after_peace=" << simple_fs::native_to_utf8(view.frontend.recruit_message) << " sound=" << view.last_state_sound << "\n";
						{ // Aggressive expansion toward the player after the peace (preview_observer_ae), the largest ten.
							const unsigned ae_target = unsigned(view.frontend.playing_country());
							std::vector<std::pair<double, std::string>> ae;
							for(auto const& k : data.catalog.countries)
								for(auto const& o : k.opinions) if(o.target == ae_target && o.modifier == "aggressive_expansion") ae.push_back({o.value, k.tag});
							std::ranges::sort(ae);
							study_report << "ae_after_peace observers=" << ae.size();
							for(size_t i = 0; i < ae.size() && i < 10; ++i) study_report << " " << ae[i].second << "=" << ae[i].first;
							study_report << "\n";
						}
						{ // Separatism in a province taken in the peace (preview_separatism_years) and its unrest.
							auto const& cy = data.catalog.province_conquered_year;
							for(size_t p = 1; p < cy.size(); ++p) if(cy[p] != INT_MIN) {
								const auto u = preview_province_unrest(data.catalog, uint16_t(p));
								study_report << "separatism province=" << data.catalog.province_profiles[p].original_id << " years=" << preview_separatism_years(data.catalog, uint16_t(p))
									<< " devastation=" << (p < data.catalog.province_devastation.size() ? data.catalog.province_devastation[p] : 0.0) << " unrest=" << u.total << " (separatism " << u.separatism << ", culture " << u.culture << ", religion " << u.religion << ", national " << u.national << ")\n";
								break;
							}
						}
						study_report << "prestige_after_peace player=" << data.catalog.countries[view.frontend.playing_country()].prestige << " castile=" << data.catalog.countries[castile].prestige << "\n";
						study_report << "revanchism_after_peace castile=" << data.catalog.countries[castile].revanchism << "\n";
						study_report << "dip_spent=" << (dip_before - data.catalog.countries[player_id].military.power[1]) << "\n";
						study_report << "gold loan=" << loan << " player_treasury=" << treasury_player << "->" << data.catalog.countries[player_id].military.treasury << " castile_treasury=" << treasury_castile << "->" << data.catalog.countries[castile].military.treasury << "\n";
						const double state_before = preview_state_upkeep(data.catalog, castile, 5632.f), fort_before = preview_fort_upkeep(data.catalog, castile);
						preview_advance_loans(data.catalog);
						study_report << "inflation_effect castile state_upkeep=" << state_before << "->" << preview_state_upkeep(data.catalog, castile, 5632.f) << " fort_upkeep=" << fort_before << "->" << preview_fort_upkeep(data.catalog, castile) << " infantry_cost_mod=" << preview_start_modifier(data.catalog.countries[castile], "infantry_cost") << "\n";
						study_report << "loans castile=" << data.catalog.countries[castile].military.loans.size() << " treasury=" << data.catalog.countries[castile].military.treasury <<
							" interest=" << preview_monthly_interest(data.catalog.countries[castile]) << " inflation=" << data.catalog.countries[castile].military.inflation << "\n";
						study_report << "tax_after_peace player=" << tax_before_peace << "->" << data.catalog.countries[player_id].economy.monthly_tax << " castile=" << castile_tax_before << "->" << data.catalog.countries[castile].economy.monthly_tax << "\n";
						{
							// Overextension from the ceded provinces, then one of them cored (eu4_preview_cores.hpp).
							auto& france = data.catalog.countries[player_id];
							uint16_t ceded = 0;
							for(size_t p = 1; p < data.catalog.owners.size() && !ceded; ++p)
								if(data.catalog.owners[p] == player_id && !preview_has_core(data.catalog, uint16_t(p), unsigned(player_id))) ceded = uint16_t(p);
							const double overextension_before = france.overextension, stability_cost_before = preview_stability_cost(data.catalog.defines, france);
							const double adm_saved = france.military.power[0];
							france.military.power[0] = 999;
							const double cost = preview_core_cost(data.catalog, ceded, unsigned(player_id));
							const unsigned months = preview_core_months(data.catalog, ceded, unsigned(player_id));
							const bool started = preview_start_core(data.catalog, ceded, unsigned(player_id));
							for(unsigned m = 0; m < months; ++m) preview_advance_coring(data.catalog);
							preview_aggregate_economy(data.catalog);
							study_report << "coring province=" << ceded << " cost=" << cost << " months=" << months << " started=" << started << " cored=" <<
								preview_has_core(data.catalog, ceded, unsigned(player_id)) << " overextension=" << overextension_before << "->" << france.overextension <<
								" stability_cost=" << stability_cost_before << "->" << preview_stability_cost(data.catalog.defines, france) << "\n";
							france.military.power[0] = adm_saved;
						}
					}
					auto& player_nation = data.catalog.countries[view.frontend.playing_country()];
					view.activate_ui({preview_ui_action::boost_stability, 0});
					{
						// Event state: a timed country modifier and a flag (eu4_preview_events.hpp).
						auto& events_nation = data.catalog.countries[view.frontend.playing_country()];
						const double before = preview_start_modifier(events_nation, "land_maintenance_modifier");
						const bool added = preview_add_country_modifier(data.catalog, view.frontend.playing_country(), "war_taxes", view.state.current_date.value, 30);
						preview_set_country_flag(events_nation, "mercator_study_flag");
						const double during = preview_start_modifier(events_nation, "land_maintenance_modifier");
						preview_expire_country_modifiers(data.catalog, preview_day(view.state.current_date.value + 31));
						study_report << "event_modifier added=" << added << " land_maintenance=" << before << "->" << during << "->" << preview_start_modifier(events_nation, "land_maintenance_modifier") <<
							" flag=" << preview_has_country_flag(events_nation, "mercator_study_flag") << " still_has=" << preview_has_country_modifier(events_nation, "war_taxes") << "\n";
						{
							// Random (mean time to happen) country events for the player: how their triggers evaluate now.
							size_t yes_count = 0, no_count = 0, undecided = 0, no_trigger = 0;
							preview_trigger_scope scope{&data.catalog, view.frontend.playing_country(), 1444};
							for(auto const& e : data.catalog.country_events) {
								if(e.triggered_only || e.mtth_months <= 0) continue;
								if(!e.trigger) { ++no_trigger; continue; }
								const auto holds = preview_eval_trigger(*data.catalog.event_documents[e.document], e.trigger, scope);
								if(!holds) ++undecided; else if(*holds) ++yes_count; else ++no_count;
							}
							{
								// Province events (mean time to happen) in France's provinces: how their triggers evaluate.
								size_t p_true = 0, p_false = 0, p_undecided = 0, events_with_mtth = 0;
								std::unordered_map<std::string, size_t> undecided_keys;
								preview_undecided_keys = &undecided_keys;
								for(auto const& e : data.catalog.country_events) {
									if(!e.province || e.triggered_only || e.mtth_months <= 0 || !e.trigger) continue;
									++events_with_mtth;
									for(size_t p = 1; p < data.catalog.owners.size(); ++p) {
										if(data.catalog.owners[p] != view.frontend.playing_country()) continue;
										const auto holds = preview_eval_trigger(*data.catalog.event_documents[e.document], e.trigger,
											{&data.catalog, unsigned(view.frontend.playing_country()), 1444, uint16_t(p)});
										if(!holds) ++p_undecided; else if(*holds) ++p_true; else ++p_false;
									}
								}
								study_report << "province_events mtth=" << events_with_mtth << " true=" << p_true << " false=" << p_false << " undecided=" << p_undecided << "\n";
								preview_undecided_keys = nullptr;
								std::vector<std::pair<size_t, std::string>> ranked;
								for(auto const& [k, n] : undecided_keys) ranked.emplace_back(n, k);
								std::ranges::sort(ranked, std::greater{});
								study_report << "province_events_undecided";
								for(size_t k = 0; k < ranked.size() && k < 40; ++k) study_report << " " << ranked[k].second << "=" << ranked[k].first;
								study_report << "\n";
							}
							study_report << "events country=" << data.catalog.country_events.size() << " mtth_true=" << yes_count << " false=" << no_count << " undecided=" << undecided << " no_trigger=" << no_trigger << "\n";
							{
								// Ten years of monthly rolls for the player, taking each fired event's first option.
								std::mt19937 event_dice(1444);
								data.catalog.player = unsigned(view.frontend.playing_country());
								size_t fired = 0, skipped = 0;
								std::string first_ids;
								const double treasury_before = data.catalog.countries[view.frontend.playing_country()].military.treasury, prestige_before = data.catalog.countries[view.frontend.playing_country()].prestige;
								for(int month = 0; month < 120; ++month) {
									const int year = 1444 + month / 12;
									preview_roll_events(data.catalog, view.frontend.playing_country(), year, event_dice);
									preview_run_pulses(data.catalog, view.frontend.playing_country(), unsigned(month + 1), year, event_dice);
									preview_roll_province_events(data.catalog, view.frontend.playing_country(), year, event_dice);
									data.catalog.today = preview_day(view.state.current_date.value + month * 30);
									for(size_t guard = 0; !data.catalog.pending_events.empty() && guard < 20; ++guard) {
										const auto pending = data.catalog.pending_events.front();
										const auto id = pending.id;
										data.catalog.pending_events.erase(data.catalog.pending_events.begin());
										if(const auto* e = preview_find_event(data.catalog, id)) {
											++fired;
											if(first_ids.size() < 200) first_ids += id + (pending.province ? "@p" : "") + " ";
											skipped += preview_apply_event_option(data.catalog, view.frontend.playing_country(), *e, 0, preview_day(view.state.current_date.value + month * 30), year, pending.from, pending.province);
										}
									}
								}
								study_report << "events_fired ten_years=" << fired << " effects_skipped=" << skipped << " treasury=" << treasury_before << "->" << data.catalog.countries[view.frontend.playing_country()].military.treasury <<
									" prestige=" << prestige_before << "->" << data.catalog.countries[view.frontend.playing_country()].prestige << " ids=" << first_ids << "\n";
								// The event window with the first event that fired, then the player's choice of its first option.
								if(const auto space = first_ids.find(' '); space != std::string::npos) {
									const auto shown_id = first_ids.substr(0, space);
									const auto peace_before = view.frontend.peace_target;
									view.frontend.peace_target = 0;
									data.catalog.pending_events = {shown_id};
									snap("-event", 1300);
									const double treasury_at = data.catalog.countries[view.frontend.playing_country()].military.treasury;
									view.activate_ui({preview_ui_action::event_choose, 1});
									study_report << "event_window id=" << shown_id << " options=" << view.frontend.event_option_indices.size() <<
										" pending_after=" << data.catalog.pending_events.size() << " treasury=" << treasury_at << "->" <<
										data.catalog.countries[view.frontend.playing_country()].military.treasury << "\n";
									data.catalog.pending_events.clear();
									view.frontend.peace_target = peace_before;
								}
								{
									// The ruler's title: the first government_names entry that is not false.
									size_t entry_index = 0;
									for(auto const& entry : data.catalog.government_names) {
										const auto holds = entry.trigger ? preview_eval_trigger(*data.catalog.event_documents[entry.document], entry.trigger,
											{&data.catalog, unsigned(view.frontend.playing_country()), 1444}) : std::optional<bool>(true);
										if(holds != false) {
											study_report << "ruler_title entry=" << entry_index << "/" << data.catalog.government_names.size() << " holds=" << (holds ? int(*holds) : -1) <<
												" male2=" << entry.ruler_male[2] << " rank=" << data.catalog.countries[view.frontend.playing_country()].rank << "\n";
											break;
										}
										++entry_index;
									}
								}
								// Option tooltips of some events France rolled.
								for(auto const* tip_id : {"729", "861", "868", "5071", "trade.12"})
									if(const auto* e = preview_find_event(data.catalog, tip_id)) {
										const auto shown = preview_present_event(data.catalog, *e, unsigned(view.frontend.playing_country()), 1444);
										for(size_t k = 0; k < shown.option_tooltips.size(); ++k) {
											auto text = simple_fs::native_to_utf8(shown.option_names[k] + L" => " + shown.option_tooltips[k]);
											std::ranges::replace(text, '\n', '|');
											study_report << "event_tooltip " << tip_id << " " << text << "\n";
										}
									}
								// Event 729's first option: capital_scope = { add_base_tax = 1 } and add_yearly_manpower (not handled).
								if(const auto* e729 = preview_find_event(data.catalog, "729")) {
									const auto player = view.frontend.playing_country();
									const auto capital = data.catalog.countries[player].capital;
									const int tax_before = data.catalog.province_profiles[capital].development[0];
									const double monthly_before = data.catalog.countries[player].economy.monthly_tax;
									const auto skipped729 = preview_apply_event_option(data.catalog, unsigned(player), *e729, 0, preview_day(view.state.current_date.value), 1444);
									preview_aggregate_economy(data.catalog);
									study_report << "event_729 capital_base_tax=" << tax_before << "->" << data.catalog.province_profiles[capital].development[0] <<
										" monthly_tax=" << monthly_before << "->" << data.catalog.countries[player].economy.monthly_tax << " skipped=" << skipped729 << "\n";
									data.catalog.pending_events.clear();
								}
							}
						}
					}
					{
						// Technology: France's next-level costs, then one administrative level bought with 1200 power.
						const auto player_id = unsigned(view.frontend.playing_country());
						for(size_t tree = 0; tree < 3; ++tree) {
							const auto terms = preview_technology_cost_multiplier(data.catalog, player_id, tree, 1444);
							study_report << "tech_cost tree=" << tree << " level=" << player_nation.tech[tree] << " cost=" << preview_technology_cost(data.catalog, player_id, tree, 1444) <<
								" time=" << terms.time << " ahead=" << terms.ahead << " institutions=" << terms.institutions << " modifiers=" << terms.modifiers << "\n";
						}
						const double adm_before = player_nation.military.power[0];
						player_nation.military.power[0] += 1200.0;
						view.activate_ui({preview_ui_action::research_tech, 1});
						study_report << "tech_research adm_level=" << player_nation.tech[0] << " adm_power=" << adm_before << "+1200->" << player_nation.military.power[0] << "\n";
						player_nation.military.power[0] = adm_before;
						// Development: the cost of a point in the capital and in another owned province, then one bought.
						const auto capital = player_nation.capital;
						uint16_t other = 0;
						for(size_t p = 1; p < data.catalog.owners.size() && !other; ++p)
							if(data.catalog.owners[p] == player_id && p != capital) other = uint16_t(p);
						auto const& cap_dev = data.catalog.province_profiles[capital].development;
						auto const& other_dev = data.catalog.province_profiles[other].development;
						study_report << "development_cost capital=" << capital << " dev=" << cap_dev[0] + cap_dev[1] + cap_dev[2] << " cost=" <<
							preview_development_cost(data.catalog, capital, player_id) << " other=" << other << " dev=" << other_dev[0] + other_dev[1] + other_dev[2] <<
							" local=" << data.catalog.province_profiles[other].local_development_cost << " cost=" << preview_development_cost(data.catalog, other, player_id);
						const int tax_before = cap_dev[0];
						player_nation.military.power[0] += 500.0;
						view.activate_ui({preview_ui_action::buy_development, 1});
						study_report << " bought_capital_tax=" << tax_before << "->" << data.catalog.province_profiles[capital].development[0] << "\n";
						// Ideas: the slots open, the picker, then the first listed group chosen and one idea bought.
						const unsigned adm_level_saved = player_nation.tech[0];
						player_nation.tech[0] = 5; // the first idea-group slot opens at administrative technology 5
						view.activate_ui({preview_ui_action::idea_slot, unsigned(player_nation.idea_choices.size() + 1)});
						view.draw();
						snap("-ideas", 1300);
						const size_t listed = view.frontend.idea_select_rows.size();
						const unsigned first = listed ? unsigned(view.frontend.idea_select_rows.front()) + 1 : 0u;
						if(first) view.activate_ui({preview_ui_action::idea_choose, first});
						const double tradition_before = preview_country_modifier(player_nation, first ? data.catalog.idea_groups[first - 1].idea_modifiers[0].front().first : std::string{});
						const auto power_kind = first ? data.catalog.idea_groups[first - 1].category : 0u;
						const double saved_power = player_nation.military.power[power_kind];
						player_nation.military.power[power_kind] += 500.0;
						view.activate_ui({preview_ui_action::idea_slot, unsigned(player_nation.idea_choices.size())});
						study_report << "ideas groups=" << data.catalog.idea_groups.size() << " slots=" << preview_idea_slots(data.catalog, player_nation) <<
							" listed=" << listed << " chosen=" << (first ? data.catalog.idea_groups[first - 1].key : std::string("-")) <<
							" cost=" << preview_idea_cost(data.catalog, player_nation) << " taken=" << (player_nation.idea_choices.empty() ? 0 : int(player_nation.idea_choices.back().taken)) <<
							" first_modifier=" << tradition_before << "->" << (first ? preview_country_modifier(player_nation, data.catalog.idea_groups[first - 1].idea_modifiers[0].front().first) : 0.0) << "\n";
						if(first && !player_nation.idea_choices.empty()) {
							// The chosen group with one idea (its abandon button), then abandoned: refund and IDEA_TO_TECH undone.
							view.frontend.open_management(preview_management_page::ideas);
							view.draw();
							snap("-ideas-chosen", 1305);
							const auto key = preview_idea_tech_cost_key(power_kind);
							const double discount = preview_country_modifier(player_nation, key), power_before = player_nation.military.power[power_kind];
							view.activate_ui({preview_ui_action::idea_abandon, unsigned(player_nation.idea_choices.size())});
							study_report << "ideas_abandon tech_cost_modifier=" << discount << "->" << preview_country_modifier(player_nation, key)
								<< " refund=" << (player_nation.military.power[power_kind] - power_before) << " groups=" << player_nation.idea_choices.size()
								<< " first_modifier=" << preview_country_modifier(player_nation, data.catalog.idea_groups[first - 1].idea_modifiers[0].front().first) << "\n";
						}
						player_nation.military.power[power_kind] = saved_power;
						player_nation.tech[0] = adm_level_saved;
							{
								// Advisors: France's historical pool at the start, one hired (salary, monthly power).
								preview_place_historical_advisors(data.catalog, 0);
								{ std::mt19937 pool_dice(1444); preview_fill_advisor_pools(data.catalog, 0, pool_dice); } // the start's generated advisors
								std::string pool;
								for(auto const& a : player_nation.advisor_pool) pool += a.type + ":" + std::to_string(a.skill) + (a.discount ? "d " : " ");
								const size_t pool_size = player_nation.advisor_pool.size();
								const double adm_gain_before = preview_monthly_power(data.catalog.defines, player_nation, 0);
								size_t hire = player_nation.advisor_pool.size();
								for(size_t k = 0; k < player_nation.advisor_pool.size(); ++k) if(player_nation.advisor_pool[k].category == 0) { hire = k; break; }
								double salary = 0;
								if(hire < player_nation.advisor_pool.size()) {
									preview_hire_advisor(data.catalog, player_nation, hire, 0);
									salary = preview_advisor_salary(data.catalog, player_nation, *player_nation.advisors[0], 1444);
								}
								study_report << "advisors pool=" << pool_size << " [" << pool << "] hired_adm=" <<
									(player_nation.advisors[0] ? player_nation.advisors[0]->type : std::string("-")) << " salary=" << salary <<
									" adm_gain=" << adm_gain_before << "->" << preview_monthly_power(data.catalog.defines, player_nation, 0) << "\n";
								if(player_nation.advisors[0]) { // promotion, with Cradle of Civilization on for the study
									const auto saved_dlcs = data.catalog.active_dlcs;
									const double treasury_before = player_nation.military.treasury;
									player_nation.military.treasury += 1000;
									const bool off = preview_can_promote(data.catalog, player_nation, 0, 1444);
									data.catalog.active_dlcs.push_back("Cradle of Civilization");
									const int skill_before = player_nation.advisors[0]->skill;
									const double cost = preview_promote_cost(data.catalog, player_nation, *player_nation.advisors[0], 1444);
									const bool promoted = preview_promote_advisor(data.catalog, player_nation, 0, 1444);
									study_report << "advisor_promote without_dlc=" << off << " promoted=" << promoted << " skill=" << skill_before << "->" << player_nation.advisors[0]->skill
										<< " cost=" << cost << "\n";
									data.catalog.active_dlcs = saved_dlcs;
									player_nation.military.treasury = treasury_before;
								}
								preview_fire_advisor(data.catalog, player_nation, 0);
								// Rulers: kill_ruler crowns the heir; define_ruler sets a new ruler.
								static std::vector<std::shared_ptr<mercator::eu4::script::Document>> study_scripts;
								const auto run = [&](char const* text) {
									study_scripts.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(text, "study")));
									std::mt19937 dice(7);
									preview_effect_context ctx{&data.catalog, unsigned(player_id), uint16_t(0), 1444, &data.catalog.pending_events};
									ctx.random = &dice;
									preview_run_effects(*study_scripts.back(), 0, ctx);
									return ctx.unhandled;
								};
								{
									// Natural succession (eu4_preview_rulers.hpp): France's chances today, then 100 years of daily rolls
									// for every country on a copy of the countries (restored afterwards).
									const int fr_age = preview_years_since(data.catalog, player_nation.ruler_birth);
									study_report << "succession france ruler_age=" << fr_age << " inaugurated_years=" << preview_years_since(data.catalog, player_nation.ruler_inauguration) <<
										" death=" << preview_ruler_death_chance(data.catalog, player_nation, fr_age) << "/182500 heir_birth=" << preview_heir_birth_chance(data.catalog, player_nation) <<
										"/182500 gov heir=" << player_nation.gov_heir << " monarchy=" << player_nation.gov_monarchy << " elective=" << player_nation.gov_elective <<
										" harem=" << player_nation.gov_harem << " names=" << player_nation.monarch_names.size();
									const auto saved_countries = data.catalog.countries;
									const auto saved_today = data.catalog.today;
									const auto saved_pending = data.catalog.pending_events;
									const auto saved_ai_events = data.catalog.ai_events;
									const auto saved_global_flags = data.catalog.global_flags;
									const auto saved_targets = data.catalog.event_targets;
									const auto saved_profiles = data.catalog.province_profiles;
									data.catalog.on_actions_fired.clear();
									size_t no_dynasty = 0, no_dynasty_heir = 0, no_dynasty_culture = 0, consort_regents = 0;
									std::mt19937 dice(1444);
									size_t monarchies = 0;
									size_t dated = 0, regency_start = 0;
									for(auto const& c : data.catalog.countries) if(c.owned && c.gov_monarchy) { if(!c.ruler.empty()) ++monarchies; if(c.ruler_birth != INT_MIN) ++dated; if(c.regency || c.ruler.empty()) ++regency_start; }
									size_t deaths = 0, births = 0, heir_deaths = 0, regencies = 0;
									for(int day = 0; day < 365 * 100; ++day) {
										data.catalog.today = preview_day(saved_today + day);
										std::vector<std::wstring> rulers, heirs;
										for(auto const& c : data.catalog.countries) { rulers.push_back(c.ruler); heirs.push_back(c.heir); }
										preview_advance_rulers(data.catalog, dice);
										for(size_t k = 0; k < rulers.size(); ++k) {
											auto const& c = data.catalog.countries[k];
											if(!rulers[k].empty() && c.ruler != rulers[k]) {
												++deaths;
												if(c.gov_monarchy && !c.regency && c.ruler_dynasty.empty()) {
													++no_dynasty;
													if(c.ruler == heirs[k]) ++no_dynasty_heir;
													else if(const auto f = data.catalog.culture_names.find(c.culture_key); f == data.catalog.culture_names.end() || f->second.dynasty.empty()) ++no_dynasty_culture;
												}
												if(c.regency && !c.ruler.empty()) ++consort_regents;
											}
											if(heirs[k].empty() && !c.heir.empty()) ++births;
											else if(!heirs[k].empty() && c.heir.empty() && c.ruler != heirs[k]) ++heir_deaths;
										}
									}
									study_report << " | 100y monarchies=" << monarchies << " born_known=" << dated << " regency_start=" << regency_start << " ruler_deaths=" << deaths << " heir_births=" << births << " heir_deaths=" << heir_deaths <<
										" regencies_at_end=" << [&] { for(auto const& c : data.catalog.countries) if(c.owned && c.gov_monarchy && c.regency) ++regencies; return regencies; }() << " france_ruler_now=" << simple_fs::native_to_utf8(data.catalog.countries[player_id].ruler) <<
										" no_dynasty=" << no_dynasty << " (crowned_heirs=" << no_dynasty_heir << " culture_without_dynasties=" << no_dynasty_culture << ")" << " consort_regents=" << consort_regents << " player_events=" << data.catalog.pending_events.size() - saved_pending.size() << "\n";
									study_report << "on_actions";
									for(auto const& [name, count] : data.catalog.on_actions_fired) study_report << " " << name << "=" << count;
									{
										size_t republics = 0, term = 0;
										for(auto const& c : data.catalog.countries) if(c.owned && c.gov_republic) { ++republics; if(c.gov_term_election) ++term; }
										const auto venice = data.catalog.tag_index.find("VEN");
										size_t juniors = 0, shared = 0;
										for(auto const& c : data.catalog.countries)
											if(c.owned && c.subject_type == "personal_union" && c.overlord) { ++juniors; if(c.ruler == data.catalog.countries[c.overlord].ruler && c.heir == data.catalog.countries[c.overlord].heir) ++shared; }
										size_t juniors_start = 0;
										for(auto const& c : saved_countries) if(c.owned && c.subject_type == "personal_union") ++juniors_start;
										study_report << " | union_juniors=" << juniors_start << "->" << juniors << " sharing_ruler_and_heir=" << shared;
										for(size_t k = 1; k < data.catalog.countries.size(); ++k)
											if(data.catalog.countries[k].subject_type == "personal_union" && saved_countries[k].subject_type != "personal_union")
												study_report << " " << saved_countries[k].tag << "<" << data.catalog.countries[data.catalog.countries[k].overlord].tag;
										study_report << " | republics=" << republics << " term_election=" << term << " venice_term=" <<
											(venice == data.catalog.tag_index.end() ? -1 : preview_term_years(data.catalog.countries[venice->second])) << "\n";
									}
									data.catalog.countries = saved_countries;
									data.catalog.today = saved_today;
									data.catalog.pending_events = saved_pending;
									data.catalog.ai_events = saved_ai_events;
									data.catalog.global_flags = saved_global_flags;
									data.catalog.event_targets = saved_targets;
									data.catalog.province_profiles = saved_profiles;
								}
								{
									// Opinions (eu4_preview_events.hpp): add twice (stacks), the trigger, the year tick's decay, expiry.
									const auto eng = data.catalog.tag_index.at("ENG");
									const auto opinion_of = [&](std::string const& name) {
										for(auto const& o : player_nation.opinions) if(o.target == eng && o.modifier == name) return o.value;
										return -999.0;
									};
									const auto unhandled_add = run("add_opinion = { who = ENG modifier = insulted } add_opinion = { who = ENG modifier = had_war_with_us } add_opinion = { who = ENG modifier = had_war_with_us }");
									const auto probe = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse("has_opinion_modifier = { who = ENG modifier = insulted }", "study"));
									study_scripts.push_back(probe);
									const auto holds = preview_eval_trigger(*probe, 0, {&data.catalog, unsigned(player_id), 1444});
									study_report << "opinions insulted=" << opinion_of("insulted") << " had_war_x2=" << opinion_of("had_war_with_us") << " has_modifier=" << (holds == true) <<
										" unhandled=" << unhandled_add;
									const auto saved_today = data.catalog.today;
									preview_opinion_year_tick(data.catalog);
									study_report << " after_year insulted=" << opinion_of("insulted") << " had_war=" << opinion_of("had_war_with_us");
									data.catalog.today = preview_day(saved_today + 3700);
									preview_expire_opinions(data.catalog);
									study_report << " after_3700_days insulted=" << opinion_of("insulted") << "\n";
									data.catalog.today = saved_today;
									run("remove_opinion = { who = ENG modifier = insulted } remove_opinion = { who = ENG modifier = had_war_with_us }");
								}
								{
									// change_religion (eu4_preview_events.hpp): the country, then the capital, and back.
									const auto before = player_nation.religion_key;
									const auto tolerance_before = player_nation.tolerance;
									const auto unhandled_religion = run("change_religion = sunni capital_scope = { change_religion = sunni }");
									study_report << "religion " << before << "->" << player_nation.religion_key << " group=" << player_nation.religion_group_key << " name=" <<
										simple_fs::native_to_utf8(player_nation.religion) << " tolerance_own=" << tolerance_before[0] << "->" << player_nation.tolerance[0] <<
										" heretic=" << tolerance_before[1] << "->" << player_nation.tolerance[1] << " capital=" << data.catalog.province_profiles[player_nation.capital].religion_key <<
										" label=" << simple_fs::native_to_utf8(data.catalog.province_labels[data.catalog.province_profiles[player_nation.capital].religion]) << " unhandled=" << unhandled_religion;
									run("change_religion = catholic capital_scope = { change_religion = catholic }");
									study_report << " back=" << player_nation.religion_key << " tolerance_own=" << player_nation.tolerance[0] << "\n";
								}
								{
									// Institutions (eu4_preview_institutions.hpp): the start, then 40 years of month and year ticks.
									const auto t0 = std::chrono::steady_clock::now();
									const auto study_today = data.catalog.today;
									data.catalog.today = 0; // the institutions start at the start date
									preview_start_institutions(data.catalog);
									const auto saved_presence = data.catalog.province_institutions;
									const auto saved_spawned = data.catalog.institution_spawned;
									const auto saved_origin = data.catalog.institution_origin;
									const auto saved_pending = data.catalog.pending_events;
									const auto saved_today = data.catalog.today;
									(void)study_today;
									const auto count = [&](size_t k, float at) {
										size_t n = 0;
										for(size_t p = 1; p < data.catalog.province_institutions.size(); ++p)
											if(preview_owned_land(data.catalog, p) && data.catalog.province_institutions[p][k] >= at) ++n;
										return n;
									};
									size_t owned = 0;
									for(size_t p = 1; p < data.catalog.province_profiles.size(); ++p) if(preview_owned_land(data.catalog, p)) ++owned;
									{
										const auto probe = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse("is_institution_enabled = feudalism region = italy_region is_state = yes NOT = { province_id = 126 } is_island = no development = 20 is_capital = yes normal_or_historical_nations = no", "study"));
										study_scripts.push_back(probe);
										uint16_t florence = 0;
										for(size_t p = 1; p < data.catalog.province_profiles.size(); ++p) if(data.catalog.province_profiles[p].original_id == 116) florence = uint16_t(p);
										study_report << "probe florence";
										for(auto c = probe->nodes[0].first_child; c; c = probe->nodes[c].next_sibling) {
											const auto h = preview_eval_trigger_node(*probe, c, {&data.catalog, data.catalog.owners[florence], 1450, florence});
											study_report << " " << probe->nodes[c].key << "=" << (h ? (*h ? "T" : "F") : "?");
										}
										study_report << "\n";
									}
									study_report << "institutions owned=" << owned << " start:";
									for(size_t k = 0; k < data.catalog.institution_keys.size(); ++k)
										study_report << " " << data.catalog.institution_keys[k] << "=" << count(k, 100.f) << (data.catalog.institution_spawned[k] ? "s" : "");
									std::mt19937 dice(1444);
									std::string spawns;
									for(int month = 1; month <= 12 * 40; ++month) {
										data.catalog.today = preview_day(preview_add_months(data.catalog, int(saved_today), month));
										const auto before = data.catalog.institution_spawned;
										if(month % 12 == 2) preview_institutions_year(data.catalog, dice); // January 1 (the start is November 11)
										for(size_t k = 0; k < before.size(); ++k)
											if(!before[k] && data.catalog.institution_spawned[k])
												spawns += " " + data.catalog.institution_keys[k] + "@" + std::to_string(preview_calendar_year(data.catalog)) + ":" +
													std::to_string(data.catalog.province_profiles[data.catalog.institution_origin[k]].original_id);
										preview_institutions_month(data.catalog);
									}
									{
										const auto france_capital = uint16_t(player_nation.capital);
										const float before_presence = data.catalog.province_institutions[france_capital][1];
										const auto unhandled_inst = run("capital_scope = { add_institution_embracement = { which = renaissance value = 30 } }");
										study_report << " | effect renaissance " << before_presence << "->" << data.catalog.province_institutions[france_capital][1] << " unhandled=" << unhandled_inst;
									}
									study_report << " | spawns" << spawns << " | 1484 (100% / >0%):";
									for(size_t k = 0; k < data.catalog.institution_keys.size(); ++k)
										if(data.catalog.institution_spawned[k]) study_report << " " << data.catalog.institution_keys[k] << "=" << count(k, 100.f) << "/" << count(k, 0.01f);
									{
										const unsigned tus = data.catalog.owners[data.catalog.institution_origin[1] ? data.catalog.institution_origin[1] : 1];
										auto& tuscany = data.catalog.countries[tus];
										const auto saved_tuscany = tuscany;
										tuscany.military.treasury = 1000;
										const size_t ren = 1;
										study_report << " | " << tuscany.tag << " renaissance share=" << preview_institution_share(data.catalog, tus, ren) << " cost=" <<
											preview_embrace_cost(data.catalog, tus, ren) << " can=" << preview_can_embrace(data.catalog, tus, ren);
										std::mt19937 embrace_dice(1);
										const double dev_cost = preview_country_modifier(tuscany, "development_cost");
										const bool embraced = preview_embrace_institution(data.catalog, tus, ren, &embrace_dice);
										study_report << " embraced=" << embraced << " treasury=" << tuscany.military.treasury << " development_cost=" << dev_cost << "->" << preview_country_modifier(tuscany, "development_cost");
										tuscany = saved_tuscany;
									}
									study_report << " ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() << "\n";
									data.catalog.province_institutions = saved_presence;
									data.catalog.institution_spawned = saved_spawned;
									data.catalog.institution_origin = saved_origin;
									data.catalog.pending_events = saved_pending;
									data.catalog.today = study_today;
								}
								{
									// add_government_reform (eu4_preview_events.hpp): France's feudalism_reform level gets autocracy_reform, then back.
									std::string before;
									for(auto const& k : player_nation.reform_keys) before += k + ",";
									const double absolutism_before = preview_country_modifier(player_nation, "max_absolutism");
									const auto unhandled_reform = run("add_government_reform = autocracy_reform");
									std::string after;
									for(auto const& k : player_nation.reform_keys) after += k + ",";
									study_report << "reforms " << before << " -> " << after << " max_absolutism=" << absolutism_before << "->" <<
										preview_country_modifier(player_nation, "max_absolutism") << " heir=" << player_nation.gov_heir << " unhandled=" << unhandled_reform;
									run("add_government_reform = feudalism_reform");
									study_report << " back max_absolutism=" << preview_country_modifier(player_nation, "max_absolutism") << "\n";
								}
								{
									// infantry = ROOT in the capital, and free_vassal of France's first subject (eu4_preview_events.hpp).
									const size_t armies_before = data.catalog.armies.size();
									size_t regiments_before = 0;
									for(auto const& a : data.catalog.armies) if(a.owner == unsigned(player_id)) regiments_before += a.units.size();
									const auto unhandled_units = run("capital_scope = { infantry = ROOT cavalry = ROOT }");
									size_t regiments_after = 0;
									for(auto const& a : data.catalog.armies) if(a.owner == unsigned(player_id)) regiments_after += a.units.size();
									study_report << "effects regiments " << regiments_before << "->" << regiments_after << " armies " << armies_before << "->" << data.catalog.armies.size() << " unhandled=" << unhandled_units;
									if(!player_nation.subjects.empty()) {
										const auto subject = player_nation.subjects.front().first;
										const auto saved_subject = data.catalog.countries[subject];
										const auto saved_subjects = player_nation.subjects;
										const auto saved_sprites = player_nation.subject_sprites;
										const auto tag = data.catalog.countries[subject].tag;
										const auto type = data.catalog.countries[subject].subject_type;
										const auto unhandled_free = run(("free_vassal = " + tag).c_str());
										study_report << " free_vassal " << tag << " (" << type << ") overlord_now=" << data.catalog.countries[subject].overlord << " subjects_left=" << player_nation.subjects.size() << " unhandled=" << unhandled_free;
										data.catalog.countries[subject] = saved_subject; // restored for the studies after this one
										player_nation.subjects = saved_subjects;
										player_nation.subject_sprites = saved_sprites;
									}
									study_report << "\n";
								}
								{
									// add_power_projection (eu4_preview_events.hpp): twice 25, then a year tick's decay.
									const auto pp = [&] { double v = 0; for(auto const& [t, x] : player_nation.power_projection) if(t == "mission_rewards_power_projection") v = x; return v; };
									const auto unhandled_pp = run("add_power_projection = { type = mission_rewards_power_projection amount = 25 } add_power_projection = { type = mission_rewards_power_projection amount = 25 }");
									const double added = pp();
									const auto saved_pp = player_nation.power_projection;
									preview_power_projection_year_tick(data.catalog);
									study_report << "power_projection added=" << added << " after_year=" << pp() << " unhandled=" << unhandled_pp << "\n";
									player_nation.power_projection.clear();
								}
								{
									// Splendor (eu4_preview_events.hpp): a month's accrual, then add_splendor.
									const double before = player_nation.splendor;
									const bool moh = std::ranges::find(data.catalog.active_dlcs, std::string("Mandate of Heaven")) != data.catalog.active_dlcs.end();
									preview_splendor_month(data.catalog);
									const double month = player_nation.splendor;
									const auto unhandled_splendor = run("add_splendor = 400");
									study_report << "splendor mandate_of_heaven=" << moh << " " << before << "->" << month << " after_add=" << player_nation.splendor <<
										" monthly_splendor=" << preview_country_modifier(player_nation, "monthly_splendor") << " unhandled=" << unhandled_splendor << "\n";
									for(auto& k : data.catalog.countries) k.splendor = 0;
								}
								const auto ruler_before = simple_fs::native_to_utf8(player_nation.ruler);
								const auto heir_before = simple_fs::native_to_utf8(player_nation.heir);
								const double stability_before = player_nation.stability;
								run("kill_ruler = yes");
								study_report << "rulers killed=" << ruler_before << " new=" << simple_fs::native_to_utf8(player_nation.ruler) << " (heir was " << heir_before << ") skills=" <<
									player_nation.ruler_skills[0] << "/" << player_nation.ruler_skills[1] << "/" << player_nation.ruler_skills[2] << " legitimacy=" << player_nation.legitimacy <<
									" stability=" << stability_before << "->" << player_nation.stability << " heir_now=" << (player_nation.heir.empty() ? "none" : "some");
								const auto unhandled = run("define_ruler = { name = \"Test\" adm = 5 dip = 4 age = 30 }");
								study_report << " defined=" << simple_fs::native_to_utf8(player_nation.ruler) << " " << player_nation.ruler_skills[0] << "/" << player_nation.ruler_skills[1] << "/" <<
									player_nation.ruler_skills[2] << " unhandled=" << unhandled << "\n";
							}
						{
							// Buildings: the build list in the selected province, the first option started and finished.
							view.activate_ui({preview_ui_action::build_open, 0});
							view.draw();
							snap("-build", 1300);
							std::string options;
							for(const auto b : view.frontend.build_rows) options += data.catalog.building_defs[b].key + " ";
							const size_t listed_buildings = view.frontend.build_rows.size();
							const auto first_building = listed_buildings ? view.frontend.build_rows.front() : uint16_t(0);
							const double treasury_saved = player_nation.military.treasury;
							player_nation.military.treasury += 1000.0;
							const double building_tax_before = player_nation.economy.monthly_tax;
							auto const& dev_before = data.catalog.province_profiles[view.selected].development;
							const int development_before = dev_before[0] + dev_before[1] + dev_before[2];
							if(listed_buildings) view.activate_ui({preview_ui_action::build_choose, 1});
							const size_t started = data.catalog.constructions.size();
							for(int m = 0; m < 80 && !data.catalog.constructions.empty(); ++m) preview_advance_construction(data.catalog);
							preview_aggregate_economy(data.catalog);
							study_report << "buildings province=" << view.selected << " options=" << options << " started=" << started << " built=" <<
								(listed_buildings ? std::ranges::count(data.catalog.province_profiles[view.selected].buildings, data.catalog.building_defs[first_building].key) : 0) <<
								" cost=" << (listed_buildings ? preview_building_cost(data.catalog, unsigned(player_id), first_building) : 0.0) <<
								" development=" << development_before << "->" << (data.catalog.province_profiles[view.selected].development[0] + data.catalog.province_profiles[view.selected].development[1] + data.catalog.province_profiles[view.selected].development[2]) <<
								" tax=" << building_tax_before << "->" << player_nation.economy.monthly_tax << "\n";
							{ // Demolishing the building just finished (preview_demolish_building): its development point goes back.
								auto& built = data.catalog.province_profiles[view.selected];
								const auto at = listed_buildings ? std::ranges::find(built.buildings, data.catalog.building_defs[first_building].key) : built.buildings.end();
								if(at != built.buildings.end()) {
									const int before = built.development[0] + built.development[1] + built.development[2];
									view.activate_ui({preview_ui_action::building_demolish, unsigned(at - built.buildings.begin()) + 1});
									study_report << "building_demolished development=" << before << "->" << (built.development[0] + built.development[1] + built.development[2])
										<< " still_there=" << std::ranges::count(built.buildings, data.catalog.building_defs[first_building].key) << "\n";
								}
							}
							// Then a fort, if offered: fort level, the map's fort table and fort upkeep.
							view.activate_ui({preview_ui_action::build_open, 0});
							view.draw();
							const auto fort_row = std::ranges::find_if(view.frontend.build_rows, [&](uint16_t b) { return data.catalog.building_defs[b].key == "fort_15th"; });
							if(fort_row != view.frontend.build_rows.end()) {
								const double upkeep_before = preview_fort_upkeep(data.catalog, unsigned(player_id));
								const unsigned forts_before = player_nation.forts;
								view.activate_ui({preview_ui_action::build_choose, unsigned(fort_row - view.frontend.build_rows.begin()) + 1});
								for(int m = 0; m < 80 && !data.catalog.constructions.empty(); ++m) preview_advance_construction(data.catalog);
								auto const& paris = data.catalog.province_profiles[view.selected];
								study_report << "fort_built level=" << paris.fort_level << " map=" << int(data.catalog.fort_levels[view.selected]) << " garrison=" << paris.garrison <<
									" forts=" << forts_before << "->" << player_nation.forts << " upkeep=" << upkeep_before << "->" << preview_fort_upkeep(data.catalog, unsigned(player_id)) << "\n";
							}
							view.frontend.build_open = false;
							player_nation.military.treasury = treasury_saved;
						}
						{
							// Government reforms: the reform list with enough progress for the next level (-reforms), then the
							// first enactable reform enacted through the list.
							const auto saved_nation = player_nation;
							player_nation.reform_progress = 60; // the capture shows the bar part-filled
							view.activate_ui({preview_ui_action::reform_open, 0});
							// The capture without the event window that is pending at this point of the study.
							const auto pending_saved = data.catalog.pending_events;
							data.catalog.pending_events.clear();
							view.frontend.invalidate();
							view.draw();
							snap("-reforms", 1300);
							data.catalog.pending_events = pending_saved;
							view.frontend.invalidate();
							player_nation.reform_progress = 150;
							view.draw();
							std::string reform_listed;
							for(auto const& [key, ok] : view.frontend.reform_rows) reform_listed += key + (ok ? " " : "(blocked) ");
							size_t pick = 0;
							for(size_t r = 0; r < view.frontend.reform_rows.size(); ++r) if(view.frontend.reform_rows[r].second) { pick = r + 1; break; }
							const auto levels_before = preview_reform_levels_filled(data.catalog, player_nation);
							if(pick) view.activate_ui({preview_ui_action::reform_choose, unsigned(pick)});
							study_report << "reform_list rows=" << reform_listed << " levels=" << levels_before << "->" << preview_reform_levels_filled(data.catalog, player_nation)
								<< " progress=" << player_nation.reform_progress << " open=" << view.frontend.reform_open << "\n";
							view.frontend.reform_open = false;
							player_nation = saved_nation;
							preview_aggregate_economy(data.catalog);
						}
						player_nation.military.power[0] = adm_before;
					}
					study_report << "boost_short=" << player_nation.stability << " adm=" << player_nation.military.power[0] << "\n";
					player_nation.military.power[0] += 150.0;
					const double tax_before = player_nation.economy.monthly_tax;
					view.activate_ui({preview_ui_action::boost_stability, 0});
					study_report << "boost=" << player_nation.stability << " adm=" << player_nation.military.power[0] << " tax=" << tax_before << "->" <<
						player_nation.economy.monthly_tax << " next_cost=" << preview_stability_cost(data.catalog.defines, player_nation) << "\n";
					// A merchant in Bordeaux: collecting, then steering downstream.
					const auto player_id = view.frontend.playing_country();
					const auto channel = unsigned(std::ranges::find(catalog.trade_node_names, std::wstring(L"bordeaux")) - catalog.trade_node_names.begin());
					study_report << "trade_before=" << catalog.country_trade_income[player_id];
					view.activate_ui({preview_ui_action::merchant, channel});
					view.activate_ui({preview_ui_action::merchant_collect, 0});
					if(!player_nation.merchants_placed.empty()) {
						study_report << " travel_days=" << player_nation.merchants_placed.back().days_left << " on_the_way=" << catalog.country_trade_income[player_id];
						player_nation.merchants_placed.back().days_left = 0; // arrived
						preview_refresh_trade(data.catalog);
					}
					study_report << " collecting=" << catalog.country_trade_income[player_id];
					view.activate_ui({preview_ui_action::merchant, channel});
					view.activate_ui({preview_ui_action::merchant_transfer, 1});
					study_report << " steering=" << catalog.country_trade_income[player_id] << " merchants=" << player_nation.merchants_placed.size() << "\n";
					// A fleet with light ships protecting trade where it lies.
					for(size_t f = 0; f < catalog.armies.size(); ++f) {
						auto const& fleet = catalog.armies[f];
						if(fleet.owner != player_id || !fleet.navy || std::ranges::none_of(fleet.units, [&](auto const& u) { return catalog.unit_types[u.type].trade_power > 0; })) continue;
						view.selected_army = int(f);
						view.frontend.selected_army = int(f);
						view.selected_armies = {int(f)};
						const double before = catalog.country_trade_income[player_id];
						view.activate_ui({preview_ui_action::protect_trade, 0});
						study_report << "protect_trade fleet=" << f << " node=" << simple_fs::native_to_utf8(catalog.trade_node_names[catalog.province_profiles[fleet.location].trade_node_index]) <<
							" before=" << before << " after=" << catalog.country_trade_income[player_id] << "\n";
						view.frontend.open_management(preview_management_page::inspector);
						snap("-fleet", 1040);
						break;
					}
				}
				// A war with England (France when the owner is England), then march on the nearest of its armies. When none can
				// be reached by land (England's 1444 armies stand in England, as in the 1444 save), the war is on the owner of
				// the nearest land army the study army can reach whose owner holds two forts or more instead.
				const auto tag = catalog.countries[owner].tag;
				auto enemy_tag = tag == "ENG" ? std::string("FRA") : std::string("ENG");
				auto enemy = unsigned(std::ranges::find(catalog.countries, enemy_tag, &preview_country::tag) - catalog.countries.begin());
				const auto map_size = view.map_size_texels();
				int target = -1;
				size_t best = SIZE_MAX;
				auto const& here = catalog.armies[size_t(own_army)];
				const auto nearest_army = [&](auto&& wanted) {
					for(size_t i = 0; i < catalog.armies.size(); ++i) {
						auto const& other = catalog.armies[i];
						if(!wanted(other.owner) || other.navy || other.units.empty()) continue;
						const auto path = preview_find_path(catalog, here.location, other.location, false, map_size);
						if(!path.empty() && path.size() < best) { best = path.size(); target = int(i); }
					}
				};
				nearest_army([&](unsigned who) { return who == enemy; });
				if(target < 0) {
					// A country with at least two forts, so one is left for the assault after the siege.
					std::vector<int> forts(catalog.countries.size());
					for(size_t p = 1; p < catalog.controllers.size() && p < catalog.fort_levels.size(); ++p)
						if(catalog.fort_levels[p] && catalog.controllers[p] < forts.size()) ++forts[catalog.controllers[p]];
					nearest_army([&](unsigned who) { return who && who != owner && who != catalog.rebel_country && who < forts.size() && forts[who] >= 2; });
					if(target < 0) throw std::runtime_error("No land army reachable for the army study");
					enemy = catalog.armies[size_t(target)].owner;
					enemy_tag = catalog.countries[enemy].tag;
				}
				data.catalog.wars.push_back({{owner}, {enemy}, L"Army study war"});
				study_report << "study_enemy=" << enemy_tag << "\n";
				// The enemy stands still: it should not walk away while we march on it.
				preview_order_move(data.catalog, unsigned(own_army), catalog.armies[size_t(target)].location, map_size);
				study_report << "march_from=" << here.location << " to=" << catalog.armies[size_t(target)].location << " steps=" << best << "\n";
				const auto follow = [&](preview_army const& army) {
					auto const& p = catalog.army_positions[army.location];
					if(p.x >= 0.f) view.pin_anchor(p, {view.width * .5f, view.height * .5f});
				};
				for(int day = 0; day < 3; ++day) preview_advance_military_day(data.catalog, view.military_dice, map_size);
				follow(catalog.armies[size_t(own_army)]);
				snap("-march", 1100);
				int days = 3;
				while(catalog.armies[size_t(own_army)].state != preview_army::activity::fighting && days < 400) {
					preview_advance_military_day(data.catalog, view.military_dice, map_size);
					++days;
				}
				if(catalog.armies[size_t(own_army)].state != preview_army::activity::fighting)
					throw std::runtime_error("The army study march never reached a battle");
				const auto battle_index = catalog.armies[size_t(own_army)].battle;
				preview_advance_military_day(data.catalog, view.military_dice, map_size);
				follow(catalog.armies[size_t(own_army)]);
				snap("-battle", 1300);
				study_report << "battle_started_day=" << days << " province=" << catalog.battles[battle_index].province << "\n";
				int fight = 0;
				while(!catalog.battles[battle_index].over && fight < 200) {
					preview_advance_military_day(data.catalog, view.military_dice, map_size);
					++fight;
				}
				auto const& battle = catalog.battles[battle_index];
				study_report << "battle_days=" << battle.days << " result=" << (battle.over ? "over" : "running")
					<< " attacker_losses=" << battle.attacker.losses << " defender_losses=" << battle.defender.losses
					<< " war_exhaustion=" << catalog.countries[owner].war_exhaustion << "/" << catalog.countries[enemy].war_exhaustion
					<< " force_limit=" << catalog.countries[owner].economy.land_force_limit << "/" << catalog.countries[enemy].economy.land_force_limit << "\n";
				for(int day = 0; day < 2; ++day) preview_advance_military_day(data.catalog, view.military_dice, map_size);
				snap("-after", 1500);
				for(auto const& war : catalog.wars)
					if(war.name == L"Army study war") study_report << "battle_warscore=" << war.battle_score << "\n";
				// A siege: the owner's next army marches into the nearest province the enemy controls with no enemy army in
				// it, besieges it (-siege, ten days in) and takes it (-occupied).
				int besieger = -1;
				for(size_t i = 0; i < catalog.armies.size() && besieger < 0; ++i)
					if(int(i) != own_army && catalog.armies[i].owner == owner && !catalog.armies[i].navy && !catalog.armies[i].units.empty())
						besieger = int(i);
				if(besieger < 0) besieger = own_army;
				uint16_t objective = 0;
				size_t shortest = SIZE_MAX;
				for(size_t p = 1; p < catalog.controllers.size(); ++p) {
					if(catalog.controllers[p] != enemy || (p < catalog.water_province.size() && catalog.water_province[p])) continue;
					if(std::ranges::any_of(catalog.armies, [&](auto const& a) { return a.location == p && a.owner == enemy && !a.units.empty(); })) continue;
					const auto path = preview_find_path(catalog, catalog.armies[size_t(besieger)].location, uint16_t(p), false, map_size);
					if(!path.empty() && path.size() < shortest) { shortest = path.size(); objective = uint16_t(p); }
				}
				if(!objective) throw std::runtime_error("No enemy province to besiege in the army study");
				data.catalog.armies[size_t(besieger)].state = preview_army::activity::idle;
				preview_order_move(data.catalog, unsigned(besieger), objective, map_size);
				view.selected_army = besieger;
				view.frontend.selected_army = besieger;
				int siege_days = 0, taken_day = -1;
				bool siege_shot = false;
				while(siege_days < 800 && taken_day < 0) {
					preview_advance_military_day(data.catalog, view.military_dice, map_size);
					for(const auto [province, controller] : preview_advance_sieges(data.catalog, view.military_dice)) {
						view.set_province_ownership(province, catalog.owners[province], controller);
						if(province == objective) taken_day = siege_days;
					}
					++siege_days;
					const auto siege = std::ranges::find(catalog.sieges, objective, &preview_catalog::siege::province);
					if(!siege_shot && siege != catalog.sieges.end() && siege->days == 10) {
						follow(catalog.armies[size_t(besieger)]);
						snap("-siege", 1700);
						siege_shot = true;
					}
				}
				follow(catalog.armies[size_t(besieger)]);
				snap("-occupied", 1900);
				study_report << "occupation_warscore=" << preview_occupation_war_score(catalog, enemy, {owner}) << " province_share=" <<
					preview_province_war_score(catalog, uint16_t(catalog.armies[size_t(besieger)].location)) << "\n";
				{
					// One month of war exhaustion with the province occupied (total_occupation) for the defender.
					const double before = catalog.countries[enemy].war_exhaustion;
					preview_war_exhaustion_month(data.catalog);
					study_report << "occupation_war_exhaustion " << catalog.countries[enemy].tag << " " << before << "->" << catalog.countries[enemy].war_exhaustion << "\n";
				}
				{
					// Naval blockade: the owner's first fleet set in a sea zone next to one of the enemy's ports.
					int fleet_index = -1;
					for(size_t i = 0; i < catalog.armies.size() && fleet_index < 0; ++i)
						if(catalog.armies[i].owner == owner && catalog.armies[i].navy && !catalog.armies[i].units.empty()) fleet_index = int(i);
					uint16_t sea = 0, port = 0;
					for(size_t p = 1; p < catalog.owners.size() && !sea; ++p)
						if(catalog.owners[p] == enemy && catalog.province_profiles[p].coastal)
							for(const auto q : catalog.neighbors[p])
								if(q < catalog.water_province.size() && catalog.water_province[q]) { sea = q; port = uint16_t(p); break; }
					if(fleet_index >= 0 && sea) {
						auto& fleet = data.catalog.armies[size_t(fleet_index)];
						const auto saved_location = fleet.location;
						const auto saved_state = fleet.state;
						fleet.location = sea;
						fleet.state = preview_army::activity::idle;
						view.assign_port_seas();
						if(port < catalog.port_sea.size() && catalog.port_sea[port]) { sea = catalog.port_sea[port]; fleet.location = sea; }
						preview_update_blockades(data.catalog);
						std::string blockaded;
						for(size_t p = 1; p < catalog.province_blockaded.size(); ++p)
							if(catalog.province_blockaded[p]) blockaded += std::to_string(catalog.province_profiles[p].original_id) + " ";
						study_report << "blockade fleet_ships=" << fleet.units.size() << " sea=" << sea << " port=" << catalog.province_profiles[port].original_id << " blockaded=" << blockaded
							<< " port_positions_on_sea=" << catalog.port_sea_matched << "/" << catalog.port_sea_ports << "\n";
						fleet.location = saved_location;
						fleet.state = saved_state;
						data.catalog.province_blockaded.assign(catalog.owners.size(), false);
					} else study_report << "blockade no fleet or port\n";
				}
				// Three months of the AI: England's armies seek battles and sieges on their own.
				{
					const auto battles_before = catalog.battles.size();
					size_t english_moves = 0, english_occupations = 0;
					for(int day = 0; day < 90; ++day) {
						if(day % 30 == 0) {
							preview_advance_military_month(data.catalog);
							preview_advance_ai(data.catalog, owner, map_size);
							for(auto const& a : catalog.armies) english_moves += a.owner == enemy && a.state == preview_army::activity::moving;
						}
						preview_advance_military_day(data.catalog, view.military_dice, map_size);
						for(const auto [province, controller] : preview_advance_sieges(data.catalog, view.military_dice)) {
							view.set_province_ownership(province, catalog.owners[province], controller);
							english_occupations += controller == enemy;
						}
					}
					study_report << "ai_battles=" << (catalog.battles.size() - battles_before) << " english_orders=" << english_moves <<
						" english_occupations=" << english_occupations << std::endl;
					for(auto const& war : catalog.wars)
						if(war.goal_province)
							study_report << "war_goal " << simple_fs::native_to_utf8(war.name) << " province=" << war.goal_province << " attacker_ticking=" <<
								war.attacker_ticking << " defender_ticking=" << war.defender_ticking << "\n";
					view.frontend.selected_army = -1;
					view.state.map_state.zoom = 9.f;
					follow(catalog.armies[size_t(besieger)]);
					snap("-ai", 2100);
				}
				// An assault: the nearest enemy-held fort, besieged by the owner's strongest army with a breach opened, then
				// assaulted until it falls (or 120 days pass).
				{
					uint16_t fort = 0;
					size_t nearest = SIZE_MAX;
					int stormer = -1;
					double strongest = 0;
					for(size_t i = 0; i < catalog.armies.size(); ++i) {
						auto const& a = catalog.armies[i];
						if(a.owner != owner || a.navy || a.units.empty()) continue;
						double men = 0;
						for(auto const& u : a.units) men += u.strength * 1000.0;
						if(men > strongest) { strongest = men; stormer = int(i); }
					}
					if(stormer < 0) throw std::runtime_error("No army for the assault study");
					for(size_t p = 1; p < catalog.controllers.size() && p < catalog.fort_levels.size(); ++p) {
						if(catalog.controllers[p] != enemy || !catalog.fort_levels[p]) continue;
						const auto path = preview_find_path(catalog, catalog.armies[size_t(stormer)].location, uint16_t(p), false, map_size);
						if(!path.empty() && path.size() < nearest) { nearest = path.size(); fort = uint16_t(p); }
					}
					if(!fort) throw std::runtime_error("No enemy fort for the assault study");
					auto& stormers = data.catalog.armies[size_t(stormer)];
					stormers.location = fort;
					stormers.path.clear();
					stormers.state = preview_army::activity::idle;
					for(auto& u : stormers.units) { u.strength = 1.f; u.morale = float(catalog.countries[owner].military.land_morale); }
					// Other armies leave the province so the siege is the stormers' alone.
					for(auto& a : data.catalog.armies) if(&a != &stormers && a.location == fort && !a.navy) a.units.clear();
					preview_advance_sieges(data.catalog, view.military_dice);
					auto siege = std::ranges::find(data.catalog.sieges, fort, &preview_catalog::siege::province);
					if(siege == data.catalog.sieges.end()) throw std::runtime_error("The assault study's siege did not start");
					siege->breaches = 1;
					siege->assaulting = true;
					double men_before = 0;
					for(auto const& u : stormers.units) men_before += u.strength * 1000.0;
					const double garrison = siege->garrison;
					int assault_days = 0;
					bool taken = false;
					view.selected_army = stormer;
					view.frontend.selected_army = stormer;
					view.selected_armies = {stormer};
					follow(stormers);
					snap("-assault", 2300);
					while(assault_days < 120 && !taken) {
						for(const auto [province, controller] : preview_advance_sieges(data.catalog, view.military_dice)) {
							view.set_province_ownership(province, catalog.owners[province], controller);
							taken = taken || province == fort;
						}
						++assault_days;
					}
					double men_after = 0;
					for(auto const& u : catalog.armies[size_t(stormer)].units) men_after += u.strength * 1000.0;
					study_report << "assault_province=" << catalog.province_profiles[fort].original_id << " fort_level=" << int(catalog.fort_levels[fort]) <<
						" garrison=" << garrison << " days=" << assault_days << " taken=" << taken << " attacker_losses=" << (men_before - men_after) << std::endl;
					if(!taken) throw std::runtime_error("The assault did not take the fort");
				}
				// A naval battle: the owner's largest fleet meets the enemy's at the owner's fleet (written as -naval).
				{
					const auto largest = [&](unsigned who) {
						int best_fleet = -1;
						for(size_t i = 0; i < catalog.armies.size(); ++i)
							if(catalog.armies[i].owner == who && catalog.armies[i].navy && !catalog.armies[i].units.empty() &&
									(best_fleet < 0 || catalog.armies[i].units.size() > catalog.armies[size_t(best_fleet)].units.size()))
								best_fleet = int(i);
						return best_fleet;
					};
					const int ours = largest(owner), theirs = largest(enemy);
					if(ours >= 0 && theirs >= 0 && catalog.armies[size_t(ours)].battle == UINT_MAX && catalog.armies[size_t(theirs)].battle == UINT_MAX) {
						auto& c = data.catalog;
						c.armies[size_t(theirs)].location = c.armies[size_t(ours)].location;
						preview_catalog::battle naval_battle;
						naval_battle.province = c.armies[size_t(ours)].location;
						naval_battle.naval = true;
						naval_battle.attacker.armies = {unsigned(ours)};
						naval_battle.defender.armies = {unsigned(theirs)};
						const auto index = unsigned(c.battles.size());
						for(const int f : {ours, theirs}) {
							c.armies[size_t(f)].state = preview_army::activity::fighting;
							c.armies[size_t(f)].battle = index;
							c.armies[size_t(f)].path.clear();
						}
						c.battles.push_back(std::move(naval_battle));
						for(int day = 0; day < 4; ++day) preview_advance_military_day(c, view.military_dice, map_size);
						view.selected_army = ours;
						view.frontend.selected_army = ours;
						view.selected_armies = {ours};
						follow(c.armies[size_t(ours)]);
						snap("-naval", 2500);
						study_report << "naval_battle_days=" << c.battles[index].days << " over=" << c.battles[index].over << "\n";
						// Fight it out to see the naval war score (eu4_preview_military_sim.hpp).
						double score_before = 0;
						for(auto const& war : c.wars) if(war.name == L"Army study war") score_before = war.battle_score;
						std::vector<bool> was_over;
						for(auto const& other : c.battles) was_over.push_back(other.over);
						for(int day = 0; day < 60 && !c.battles[index].over; ++day) preview_advance_military_day(c, view.military_dice, map_size);
						for(size_t other = 0; other < c.battles.size(); ++other)
							if(c.battles[other].over && (other >= was_over.size() || !was_over[other]))
								study_report << "ended_meanwhile naval=" << c.battles[other].naval << " attacker_losses=" << c.battles[other].attacker.losses << " defender_losses=" << c.battles[other].defender.losses << " result=" << simple_fs::native_to_utf8(c.battles[other].result) << "\n";
						for(auto const& war : c.wars) if(war.name == L"Army study war")
							study_report << "naval_battle_end days=" << c.battles[index].days << " result=" << simple_fs::native_to_utf8(c.battles[index].result) <<
								" attacker_losses=" << c.battles[index].attacker.losses << " defender_losses=" << c.battles[index].defender.losses <<
								" battle_score=" << score_before << "->" << war.battle_score << "\n";
					}
				}
				study_report << "siege_province=" << catalog.province_profiles[objective].original_id << " fort_level=" <<
					int(objective < catalog.fort_levels.size() ? catalog.fort_levels[objective] : 0) << " taken_after_days=" << taken_day <<
					" controller=" << catalog.countries[catalog.controllers[objective]].tag << std::endl;
			}
			{
				// AI events (eu4_preview_events.hpp): a year of monthly event rolls for every country, the AI choosing,
				// on a copy of the catalog (restored afterwards; this study runs last).
				auto backup = data.catalog;
				auto& c = data.catalog;
				c.ai_events.clear();
				c.ai_events_run = 0;
				c.ai_events_unhandled = 0;
				std::mt19937 dice(1444);
				const auto t0 = std::chrono::steady_clock::now();
				double roll_ms = 0;
				if(!c.startup_fired) {
					c.startup_fired = true;
					preview_start_deities(c, preview_calendar_year(c), dice);
					preview_start_reform_progress(c);
					{
						std::map<std::string, int> hist;
						for(unsigned id = 1; id < c.countries.size(); ++id) if(c.countries[id].owned) { char buf[32]; std::snprintf(buf, sizeof buf, "%.3f", 3.0 * preview_reform_progress_month(c, id)); ++hist[buf]; }
						std::vector<std::pair<int, std::string>> top;
						for(auto const& [v, n] : hist) top.emplace_back(n, v);
						std::ranges::sort(top, std::greater{});
						for(char const* t : {"ENG", "FRA", "VEN", "TUR"}) {
							const auto id = unsigned(std::ranges::find(c.countries, std::string(t), &preview_country::tag) - c.countries.begin());
							if(id >= c.countries.size()) continue;
							study_report << "reforms " << t << ": levels=" << preview_reform_levels_filled(c, c.countries[id]) << " next_cost=" << preview_next_reform_cost(c, c.countries[id]) << " options:";
							for(auto const& [key, ok] : preview_reform_options(c, id, preview_calendar_year(c))) study_report << " " << key << (ok ? "" : "(blocked)");
							study_report << "\n";
						}
						if(const auto eng = unsigned(std::ranges::find(c.countries, std::string("ENG"), &preview_country::tag) - c.countries.begin()); eng < c.countries.size()) {
							auto copy = c.countries[eng];
							const auto options = preview_reform_options(c, eng, preview_calendar_year(c));
							const auto pick = std::ranges::find_if(options, [](auto const& o) { return o.second; });
							c.countries[eng].reform_progress = 150;
							const bool enacted = pick != options.end() && preview_enact_reform(c, eng, pick->first, preview_calendar_year(c));
							study_report << "reform_enact ENG " << (pick != options.end() ? pick->first : std::string("-")) << " enacted=" << enacted
								<< " progress=" << c.countries[eng].reform_progress << " levels=" << preview_reform_levels_filled(c, c.countries[eng])
								<< " next_cost=" << preview_next_reform_cost(c, c.countries[eng]) << "\n";
							c.countries[eng] = std::move(copy);
						}
						{
							// The AI's reforms: every country with 150 progress, 15 days of decisions, on a copy of the countries.
							const auto saved_countries = c.countries;
							const auto saved_today = c.today;
							std::vector<size_t> levels_before;
							for(auto& k : c.countries) { k.reform_progress = 150; levels_before.push_back(preview_reform_levels_filled(c, k)); }
							std::mt19937 reform_dice(1444);
							for(int day = 0; day < 15; ++day) { c.today = preview_day(saved_today + day); preview_ai_reforms(c, preview_calendar_year(c), reform_dice); }
							std::map<std::string, int> picks;
							size_t enacted = 0, eligible = 0;
							for(size_t id = 1; id < c.countries.size(); ++id) {
								if(!c.countries[id].owned) continue;
								++eligible;
								if(preview_reform_levels_filled(c, c.countries[id]) <= levels_before[id]) continue;
								++enacted;
								for(auto const& key : c.countries[id].reform_keys)
									if(std::ranges::find(saved_countries[id].reform_keys, key) == saved_countries[id].reform_keys.end()) ++picks[key];
							}
							std::vector<std::pair<int, std::string>> top_picks;
							for(auto const& [k, n] : picks) top_picks.emplace_back(n, k);
							std::ranges::sort(top_picks, std::greater{});
							study_report << "ai_reforms enacted=" << enacted << "/" << eligible << " top:";
							for(size_t i = 0; i < top_picks.size() && i < 8; ++i) study_report << " " << top_picks[i].second << "=" << top_picks[i].first;
							study_report << "\n";
							c.countries = saved_countries;
							c.today = saved_today;
						}
						{
							// Trade companies: a West African province handed to France (a territory there) joins its company.
							const auto fra = unsigned(std::ranges::find(c.countries, std::string("FRA"), &preview_country::tag) - c.countries.begin());
							uint16_t pick = 0;
							for(size_t p = 1; p < c.trade_company_region.size() && !pick; ++p)
								if(c.trade_company_region[p] == "trade_company_west_africa" && p < c.owners.size() && c.owners[p]) pick = uint16_t(p);
							if(fra < c.countries.size() && pick) {
								const auto saved_owner = c.owners[pick];
								const auto saved_local = c.province_governing_local;
								c.owners[pick] = fra;
								const double used_before = preview_governing_used(c, fra);
								const double power_before = preview_province_trade_power(c, pick);
								const double speed_before = c.institutions.empty() ? 0.0 : preview_institution_speed(c, 0, pick, 1445);
								const bool can = preview_can_add_trade_company(c, fra, pick);
								const bool added = preview_add_trade_company(c, fra, pick);
								study_report << "trade_company province=" << c.province_profiles[pick].original_id << " can=" << can << " added=" << added
									<< " governing=" << used_before << "->" << preview_governing_used(c, fra)
									<< " trade_power=" << power_before << "->" << preview_province_trade_power(c, pick)
									<< " institution_speed=" << speed_before << "->" << (c.institutions.empty() ? 0.0 : preview_institution_speed(c, 0, pick, 1445)) << "\n";
								{ // Strong company and trade company bonus with the company of one province.
									const double merchants_before = c.countries[fra].merchants, goods_before = c.province_local_goods[pick];
									preview_trade_companies_month(c);
									study_report << "trade_company_month strong=" << (fra < c.strong_trade_companies.size() ? c.strong_trade_companies[fra] : 0)
										<< " merchants=" << merchants_before << "->" << c.countries[fra].merchants
										<< " goods_modifier=" << goods_before << "->" << c.province_local_goods[pick] << "\n";
								}
								{ // Investments in the province's area: a warehouse, its upgrade, and the checks.
									auto& treasury = c.countries[fra].military.treasury;
									const double saved_treasury = treasury;
									treasury = 5000;
									const auto saved_dlcs = c.active_dlcs; // investments need Dharma (disabled in this install's last launch)
									c.active_dlcs.push_back("Dharma");
									const auto& area = c.province_profiles[pick].area_key;
									const auto def_of = [&](std::string_view key) {
										for(size_t d = 0; d < c.trade_investments.size(); ++d) if(c.trade_investments[d].key == key) return d;
										return c.trade_investments.size();
									};
									const size_t warehouse = def_of("company_warehouse"), depot = def_of("company_depot"), officers = def_of("officers_mess");
									const double power0 = preview_province_trade_power(c, pick), efficiency0 = c.province_local_efficiency[pick];
									const double fl0 = c.countries[fra].start_modifiers["land_forcelimit"];
									study_report << "investment dharma=" << (std::ranges::find(c.active_dlcs, std::string("Dharma")) != c.active_dlcs.end()) << " company_in_area=" << preview_has_company_province_in_area(c, fra, area) << " area=" << area << " defs=" << c.trade_investments.size() << " warehouse_cost=" << preview_investment_cost(c, fra, area, warehouse)
										<< " can=" << preview_can_invest(c, fra, area, warehouse, 1445);
									const bool made = preview_make_investment(c, fra, area, warehouse, 1445, 0);
									study_report << " made=" << made << " treasury=" << treasury << " trade_power=" << power0 << "->" << preview_province_trade_power(c, pick)
										<< " efficiency=" << efficiency0 << "->" << c.province_local_efficiency[pick]
										<< " again=" << preview_can_invest(c, fra, area, warehouse, 1445)
										<< " depot_cost=" << preview_investment_cost(c, fra, area, depot);
									const bool upgraded = preview_make_investment(c, fra, area, depot, 1445, 0);
									study_report << " upgraded=" << upgraded << " held=" << c.investments_made.size() << " trade_power=" << preview_province_trade_power(c, pick)
										<< " officers_can=" << preview_can_invest(c, fra, area, officers, 1445);
									const bool officers_made = preview_make_investment(c, fra, area, officers, 1445, 0);
									study_report << " officers_made=" << officers_made << " land_forcelimit=" << fl0 << "->" << c.countries[fra].start_modifiers["land_forcelimit"]
										<< " officers_again_elsewhere=" << preview_can_invest(c, fra, area, officers, 1445) << "\n";
									for(auto const& m : c.investments_made) preview_remove_country_modifier(c, m.country, "trade_investment_" + c.trade_investments[m.def].key);
									c.investments_made.clear();
									preview_update_investment_modifiers(c);
									treasury = saved_treasury;
									c.active_dlcs = saved_dlcs;
									study_report << "investment_restored trade_power=" << preview_province_trade_power(c, pick) << " efficiency=" << c.province_local_efficiency[pick] << "\n";
								}
								{ // Looting: a Castilian army (10 infantry, 4 cavalry) in a French province at war, 3 months; restored.
									unsigned castile_id = 0;
									for(unsigned id = 1; id < c.countries.size(); ++id) if(c.countries[id].tag == "CAS") castile_id = id;
									uint16_t target = 0;
									for(size_t q = 1; q < c.owners.size() && !target; ++q)
										if(c.owners[q] == fra && c.countries[fra].capital != q && c.province_profiles[q].kind == preview_province_kind::land) target = uint16_t(q);
									uint16_t inf = 0, cav = 0;
									for(size_t t = 0; t < c.unit_types.size(); ++t) { if(c.unit_types[t].kind == "infantry" && !inf) inf = uint16_t(t); if(c.unit_types[t].kind == "cavalry" && !cav) cav = uint16_t(t); }
									if(target && castile_id) {
										const auto saved_armies = c.armies; const auto saved_wars = c.wars; const auto saved_nations = c.countries;
										const auto saved_left = c.province_loot_left; const auto saved_last = c.province_last_looted; const auto saved_dev = c.province_devastation;
										preview_catalog::war w; w.attackers = {castile_id}; w.defenders = {fra};
										c.wars.push_back(w);
										preview_army army; army.owner = castile_id; army.location = target;
										for(int k = 0; k < 10; ++k) army.units.push_back({inf, 1.f, 3.f});
										for(int k = 0; k < 4; ++k) army.units.push_back({cav, 1.f, 3.f});
										c.armies.push_back(army);
										const double treasury0 = c.countries[castile_id].military.treasury;
										for(int m = 0; m < 3; ++m) preview_loot_month(c, int(c.today) + 30 * m);
										auto const& dv = c.province_profiles[target].development;
										study_report << "loot province=" << c.province_profiles[target].original_id << " development=" << (dv[0] + dv[1] + dv[2])
											<< " capacity=" << preview_loot_capacity(c, army) << " castile_gain=" << (c.countries[castile_id].military.treasury - treasury0)
											<< " left=" << c.province_loot_left[target] << " devastation=" << c.province_devastation[target];
									for(size_t q = 1; q < c.province_last_looted.size(); ++q) if(c.province_last_looted[q] != INT_MIN && q != target) study_report << " also=" << c.province_profiles[q].original_id << "(" << c.countries[c.owners[q]].tag << ")";
									study_report << "\n";
										c.armies = saved_armies; c.wars = saved_wars; c.countries = saved_nations;
										c.province_loot_left = saved_left; c.province_last_looted = saved_last; c.province_devastation = saved_dev;
									}
								}
								{ // Natural death and heir birth: 10 years of daily rolls with a fixed seed, counted; restored.
									const auto saved_nations = c.countries; const auto saved_today = c.today;
									std::mt19937 life_dice(1444);
									size_t rulers = 0, heirs_lost = 0, heirs_born = 0, advisors_before = 0, advisors_after = 0;
	preview_place_historical_advisors(c, int(c.today));
									for(int day = 0; day < 3650; ++day) {
										std::vector<std::wstring> ruler_before, heir_before;
										for(auto const& k : c.countries) { ruler_before.push_back(k.ruler); heir_before.push_back(k.heir); }
										preview_life_and_death_day(c, life_dice);
										for(size_t k = 1; k < c.countries.size(); ++k) {
											if(c.countries[k].ruler != ruler_before[k]) ++rulers;
											else if(heir_before[k].empty() && !c.countries[k].heir.empty()) ++heirs_born;
											else if(!heir_before[k].empty() && c.countries[k].heir.empty()) ++heirs_lost;
										}
										if(day % 30 == 0) { for(auto const& k : c.countries) advisors_before += k.advisor_pool.size() + std::ranges::count_if(k.advisors, [](auto const& a) { return a.has_value(); }); preview_advisors_month(c, int(c.today), life_dice); for(auto const& k : c.countries) advisors_after += k.advisor_pool.size() + std::ranges::count_if(k.advisors, [](auto const& a) { return a.has_value(); }); }
										++c.today;
									}
									size_t owned = 0; for(auto const& k : c.countries) if(k.owned) ++owned;
									study_report << "life_10_years countries=" << owned << " ruler_changes=" << rulers << " heirs_born=" << heirs_born << " heirs_lost=" << heirs_lost << " advisor_deaths=" << (advisors_before - advisors_after) << "\n";
									c.countries = saved_nations; c.today = saved_today;
								}
								{ // Casus belli from cb_types prerequisites: France against England and Castile.
									static auto cb_doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
										"a = { has_casus_belli = { type = cb_core target = ENG } } b = { has_casus_belli = { type = cb_claim target = ENG } } c = { has_casus_belli = { type = cb_core target = CAS } }", "study"));
									const auto show = [&](std::optional<bool> v) { return v ? (*v ? "yes" : "no") : "undecided"; };
									study_report << "casus_belli";
									for(auto cb_top = cb_doc->nodes[0].first_child; cb_top; cb_top = cb_doc->nodes[cb_top].next_sibling)
										study_report << " " << cb_doc->nodes[cb_top].key << "=" << show(preview_eval_trigger(*cb_doc, cb_top, {&c, fra, 1445}));
									study_report << "\n";
								}
								{ // Nomad and native triggers from reform flags; Golden Horde's casus belli on Muscovy.
									size_t nomads = 0, natives = 0, migratory = 0;
									for(auto const& k : c.countries) if(k.owned) { nomads += k.gov_nomad; natives += k.gov_native; migratory += k.gov_migratory; }
									const auto gol = unsigned(std::ranges::find(c.countries, std::string("GOL"), &preview_country::tag) - c.countries.begin());
									const auto mos = unsigned(std::ranges::find(c.countries, std::string("MOS"), &preview_country::tag) - c.countries.begin());
									const auto show = [&](std::optional<bool> v) { return v ? (*v ? "yes" : "no") : "undecided"; };
									study_report << "nomad_triggers nomads=" << nomads << " natives=" << natives << " migratory=" << migratory
										<< " GOL_cb_horde_vs_civ_MOS=" << (gol < c.countries.size() && mos < c.countries.size() ? show(preview_has_casus_belli(c, gol, mos, "cb_horde_vs_civ", 1445)) : "missing") << "\n";
								}
								{ // War declarations with a casus belli: France on England and on Castile (restored).
									const auto eng = unsigned(std::ranges::find(c.countries, std::string("ENG"), &preview_country::tag) - c.countries.begin());
									const auto cas = unsigned(std::ranges::find(c.countries, std::string("CAS"), &preview_country::tag) - c.countries.begin());
									for(const auto target : {eng, cas}) {
										const auto saved_wars = c.wars; const double stab = c.countries[fra].stability;
										preview_declare_war(c, fra, target);
										auto const& w = c.wars.back();
										double cost = 0, ae = 0, plain = 0;
										for(const auto p : w.goal_provinces) {
											cost += preview_peace_province_cost(c, p, w); ae += preview_peace_province_ae(c, p, fra, &w);
											plain += preview_peace_province_ae(c, p, fra);
										}
										study_report << "declare_cb " << c.countries[target].tag << " cb=" << (w.casus_belli.empty() ? "none" : w.casus_belli)
											<< " goal=" << w.war_goal << " goal_province=" << w.goal_province << " allowed=" << w.goal_provinces.size()
											<< " cost=" << cost << " ae=" << ae << " ae_without_goal=" << plain << " stability=" << stab << "->" << c.countries[fra].stability;
										study_report << " attackers="; for(const auto a : w.attackers) study_report << c.countries[a].tag << ",";
										study_report << " defenders="; for(const auto d : w.defenders) study_report << c.countries[d].tag << ",";
										study_report << "\n";
										c.wars = saved_wars; preview_set_stability(c, fra, stab);
									}
								}
								{ // Trading bonus holders (preview_trading_bonus_month, an approximation).
									preview_trading_bonus_month(c);
									study_report << "trading_bonus";
									for(auto const& [g, holders] : c.trading_bonus) for(const auto k : holders) study_report << " " << g << ":" << c.countries[k].tag;
									study_report << "\n";
								}
								{ // Province triggered modifiers after one monthly pass (restored).
									const auto saved_profiles = c.province_profiles;
									preview_triggered_modifiers_month(c);
									size_t with = 0, active = 0; std::string shown;
									for(size_t p = 1; p < c.province_profiles.size(); ++p) {
										with += !c.province_profiles[p].triggered_modifiers.empty();
										active += c.province_profiles[p].triggered_active.size();
										for(auto const& n : c.province_profiles[p].triggered_active) if(shown.size() < 200) shown += " " + std::to_string(c.province_profiles[p].original_id) + ":" + n;
									}
									study_report << "triggered_modifiers provinces=" << with << " active=" << active << shown << "\n";
									c.province_profiles = saved_profiles;
								}
								{ // Great powers at the start (preview_rank_great_powers).
									preview_rank_great_powers(c);
									study_report << "great_powers";
									for(const auto g : c.great_powers) study_report << " " << c.countries[g].tag << ":" << std::lround(preview_great_power_score(c, g));
									study_report << "\n";
								}
								{ // Ages: the next age's can_start at the start, and a year of progress (restored).
									const auto index0 = c.current_age_index; const double progress0 = c.age_progress; const auto key0 = c.current_age_key; const auto title0 = c.current_age;
									std::string next = "none", holds = "-";
									if(c.current_age_index && c.current_age_index < c.age_defs.size()) {
										auto const& a = c.age_defs[c.current_age_index];
										next = a.key;
										const auto v = a.can_start ? preview_eval_trigger(*c.event_documents[a.document], a.can_start, {&c, 0, 1445}) : std::optional<bool>(true);
										holds = v ? (*v ? "yes" : "no") : "undecided";
									}
									for(int month = 0; month < 12; ++month) preview_ages_month(c, 1445);
									study_report << "ages count=" << c.age_defs.size() << " current=" << key0 << " next=" << next << " can_start=" << holds << " progress_after_year=" << c.age_progress << "\n";
									c.current_age_index = index0; c.age_progress = progress0; c.current_age_key = key0; c.current_age = title0;
									{ // A forced change: the next age's can_start cleared and progress at 99.5; on_new_age fires (restored).
										const auto saved_nations = c.countries; const auto saved_defs = c.age_defs; const auto fired0 = c.on_actions_fired["on_new_age"];
										if(c.current_age_index < c.age_defs.size()) c.age_defs[c.current_age_index].can_start = 0;
										c.age_progress = 99.5;
										std::mt19937 age_dice{7u};
										preview_ages_month(c, 1445, &age_dice);
										study_report << "age_change new=" << c.current_age_key << " progress=" << c.age_progress << " on_new_age_fired=" << (c.on_actions_fired["on_new_age"] - fired0) << "\n";
										c.countries = saved_nations; c.age_defs = saved_defs;
										c.current_age_index = index0; c.age_progress = progress0; c.current_age_key = key0; c.current_age = title0;
									}
								}
								{ // Legitimacy and horde unity over a year, republican tradition at the year tick; restored.
									const auto saved_nations = c.countries;
									const auto tagged = [&](char const* t) {
										const auto i = unsigned(std::ranges::find(c.countries, std::string(t), &preview_country::tag) - c.countries.begin());
										if(i >= c.countries.size()) throw std::runtime_error(std::string("study tag missing: ") + t);
										return i; };
									const auto cas = tagged("CAS"), gol = tagged("GOL"), ven = tagged("VEN"), pap = tagged("PAP"), teu = tagged("TEU");
									const double cas0 = c.countries[cas].legitimacy, gol0 = c.countries[gol].horde_unity, ven0 = c.countries[ven].republican_tradition;
									const double rep0 = c.countries[cas].start_modifiers["diplomatic_reputation"], unrest0 = c.countries[cas].start_modifiers["global_unrest"];
									const double gol_disc0 = c.countries[gol].start_modifiers["discipline"];
									const double pap0 = c.countries[pap].devotion, teu0 = c.countries[teu].devotion;
									size_t below_100 = 0, monarchies = 0;
									for(auto const& k : c.countries) if(k.owned && k.gov_monarchy) { ++monarchies; below_100 += k.legitimacy < 100; }
									for(int month = 0; month < 12; ++month) preview_government_values_month(c);
									preview_republican_tradition_year(c);
									size_t rose = 0;
									for(size_t k = 1; k < c.countries.size(); ++k) if(c.countries[k].owned && c.countries[k].gov_monarchy && c.countries[k].legitimacy > saved_nations[k].legitimacy) ++rose;
									study_report << "government_values_year monarchies=" << monarchies << " below_100=" << below_100 << " rose=" << rose
										<< " CAS_legitimacy=" << cas0 << "->" << c.countries[cas].legitimacy << " (prestige " << c.countries[cas].prestige << ", yearly " << preview_country_modifier(c.countries[cas], "legitimacy") << ")"
										<< " GOL_horde_unity=" << gol0 << "->" << c.countries[gol].horde_unity << " VEN_republican_tradition=" << ven0 << "->" << c.countries[ven].republican_tradition
										<< " PAP_devotion=" << pap0 << "->" << c.countries[pap].devotion << " TEU_devotion=" << teu0 << "->" << c.countries[teu].devotion << " FRA_army_tradition=" << saved_nations[fra].military.army_tradition << "->" << c.countries[fra].military.army_tradition
										<< " (decay " << preview_country_modifier(c.countries[fra], "army_tradition_decay") << ")"<< " CAS_diplomatic_reputation=" << rep0 << "->" << c.countries[cas].start_modifiers["diplomatic_reputation"]
										<< " CAS_global_unrest=" << unrest0 << "->" << c.countries[cas].start_modifiers["global_unrest"]
										<< " GOL_discipline=" << gol_disc0 << "->" << c.countries[gol].start_modifiers["discipline"]<< " PAP_theocracy=" << c.countries[pap].gov_religion << " PAP_yearly_devotion=" << preview_country_modifier(c.countries[pap], "devotion") << " PAP_stability=" << c.countries[pap].stability << "\n";
									c.countries = saved_nations;
								}
								{ // Corruption over a year: countries gaining it, lagging-tech sources, the highest; restored.
									const auto saved_nations = c.countries;
									for(int month = 0; month < 12; ++month) preview_corruption_month(c);
									size_t gaining = 0, lagging = 0; double most = 0; std::string most_tag;
									for(auto const& k : c.countries) {
										if(!k.owned) continue;
										gaining += k.corruption > 0; lagging += k.tech_lag_corruption > 0;
										if(k.corruption > most) { most = k.corruption; most_tag = k.tag; }
									}
									study_report << "corruption_year gaining=" << gaining << " lagging_tech=" << lagging << " highest=" << most_tag << ":" << most
										<< " france=" << c.countries[fra].corruption << " france_yearly=" << preview_country_modifier(c.countries[fra], "yearly_corruption") << "\n";
									c.countries = saved_nations;
								}
								{ // Revanchism: France at 50 for a month (recovery_motivation x share); restored.
									const auto saved_nations = c.countries;
									c.countries[fra].revanchism = 50;
									const double tax0 = c.countries[fra].start_modifiers["global_tax_modifier"], unrest0 = c.countries[fra].start_modifiers["global_unrest"];
									preview_revanchism_month(c);
									study_report << "revanchism france=" << c.countries[fra].revanchism << " global_tax_modifier=" << tax0 << "->" << c.countries[fra].start_modifiers["global_tax_modifier"]
										<< " global_unrest=" << unrest0 << "->" << c.countries[fra].start_modifiers["global_unrest"] << "\n";
									c.countries = saved_nations;
								}
								{ // Devastation: a French province occupied by Castile for 12 months, then 12 months back under French control; restored.
									unsigned castile_id = 0;
									for(unsigned id = 1; id < c.countries.size(); ++id) if(c.countries[id].tag == "CAS") castile_id = id;
									uint16_t target = 0;
									for(size_t q = 1; q < c.owners.size() && !target; ++q)
										if(c.owners[q] == fra && c.countries[fra].capital != q && c.province_profiles[q].kind == preview_province_kind::land) target = uint16_t(q);
									if(target && castile_id) {
										const auto saved_controller = c.controllers[target];
										const auto saved_goods = c.province_local_goods, saved_manpower = c.province_manpower, saved_local_manpower = c.province_local_manpower;
										const auto saved_devastation = c.province_devastation, saved_applied = c.devastation_applied;
										const auto saved_profile = c.province_profiles[target];
										c.controllers[target] = castile_id;
										for(int m = 0; m < 12; ++m) preview_devastation_month(c);
										const double occupied = c.province_devastation[target], goods_occupied = c.province_local_goods[target];
										c.controllers[target] = saved_controller;
										for(int m = 0; m < 12; ++m) preview_devastation_month(c);
										study_report << "devastation province=" << saved_profile.original_id << " after_12_occupied=" << occupied << " goods_modifier=" << goods_occupied
											<< " after_12_recovering=" << c.province_devastation[target] << "\n";
										c.province_local_goods = saved_goods; c.province_manpower = saved_manpower; c.province_local_manpower = saved_local_manpower;
										c.province_devastation = saved_devastation; c.devastation_applied = saved_applied;
										c.province_profiles[target] = saved_profile;
									}
								}
								{ // Autonomy: raise it in a French province that is not the capital, then try lowering it (locked); restored.
									uint16_t target = 0;
									for(size_t q = 1; q < c.owners.size() && !target; ++q)
										if(c.owners[q] == fra && c.countries[fra].capital != q && c.province_profiles[q].kind == preview_province_kind::land) target = uint16_t(q);
									if(target) {
										const auto saved_profile = c.province_profiles[target];
										const auto saved_unrest = c.province_local_unrest;
										const double unrest0 = preview_province_unrest(c, target).total;
										const bool lower_at_zero = preview_can_change_autonomy(c, fra, target, false);
										const bool raised = preview_change_autonomy(c, fra, target, true, preview_day(c.today));
										study_report << "autonomy province=" << saved_profile.original_id << " lower_at_0=" << lower_at_zero << " raised=" << raised
											<< " autonomy=" << c.province_profiles[target].local_autonomy << " unrest=" << unrest0 << "->" << preview_province_unrest(c, target).total
											<< " lower_after=" << preview_can_change_autonomy(c, fra, target, false) << " capital_raise=" << preview_can_change_autonomy(c, fra, c.countries[fra].capital, true) << "\n";
										c.province_profiles[target] = saved_profile;
										c.province_local_unrest = saved_unrest;
									}
								}
								{ // Missionaries: a Granadan province (223) given to France, a missionary sent, days until it converts; restored.
									uint16_t granada = 0;
									for(size_t q = 1; q < c.province_profiles.size(); ++q) if(c.province_profiles[q].original_id == 223) granada = uint16_t(q);
									if(granada && fra < c.countries.size()) {
										const auto granada_owner = c.owners[granada], granada_controller = c.controllers[granada];
										const auto granada_profile = c.province_profiles[granada];
										const double granada_treasury = c.countries[fra].military.treasury;
										c.owners[granada] = fra; c.controllers[granada] = fra;
										const double before_boost = preview_missionary_strength(c, fra, granada);
										c.countries[fra].start_modifiers["global_missionary_strength"] += .06; // a study boost, taken back below
										const double mis_strength = preview_missionary_strength(c, fra, granada);
										const bool can_send = preview_can_send_missionary(c, fra, granada);
										const bool mis_sent = preview_send_missionary(c, fra, granada);
										const double mis_upkeep = preview_missionary_maintenance(c, fra, granada);
										int mis_days = 0;
										while(preview_missionary_at(c, granada) && mis_days < 20000) { preview_missionaries_day(c); ++mis_days; }
										study_report << "missionary province=223 religion=" << granada_profile.religion_key << " strength_unboosted=" << before_boost << " strength=" << mis_strength << " can=" << can_send << " sent=" << mis_sent
											<< " maintenance=" << mis_upkeep << " days=" << mis_days << " converted_to=" << c.province_profiles[granada].religion_key << "\n";
										c.province_profiles[granada] = granada_profile;
										c.owners[granada] = granada_owner; c.controllers[granada] = granada_controller;
										c.countries[fra].military.treasury = granada_treasury;
										c.countries[fra].start_modifiers["global_missionary_strength"] -= .06;
										c.missionaries.clear();
									}
								}
								c.owners[pick] = saved_owner;
								c.province_governing_local = saved_local;
								c.in_trade_company.assign(c.in_trade_company.size(), false);
								preview_trade_companies_month(c);
							}
						}
						{ // Abandon State and Make State on a non-capital French state.
							unsigned france = 0;
							for(unsigned id = 1; id < c.countries.size(); ++id) if(c.countries[id].tag == "FRA") france = id;
							uint16_t target = 0;
							const auto capital = france ? c.countries[france].capital : uint16_t(0);
							for(size_t p = 1; p < c.owners.size() && france && capital && !target; ++p)
								if(c.owners[p] == france && c.province_profiles[p].area_key != c.province_profiles[capital].area_key &&
										preview_can_abandon_state(c, france, uint16_t(p))) target = uint16_t(p);
							if(target) {
								const double used0 = preview_governing_used(c, france);
								const bool capital_refused = !preview_can_abandon_state(c, france, capital);
								const bool abandoned = preview_abandon_state(c, france, target);
								const double used1 = preview_governing_used(c, france);
								const bool can_make = preview_can_make_state(c, france, target);
								const bool made = preview_make_state(c, france, target);
								study_report << "state_buttons area=" << c.province_profiles[target].area_key << " capital_refused=" << capital_refused
									<< " abandoned=" << abandoned << " governing=" << used0 << "->" << used1 << " can_make=" << can_make << " made=" << made
									<< " governing_after=" << preview_governing_used(c, france) << "\n";
							}
						}
						// Governing capacity used and available (France 1445 save: ENG 286.52, VEN 139.75, GEN 62, MNG 1055.47).
						study_report << "governing_capacity:";
						for(unsigned id = 1; id < c.countries.size(); ++id)
							if(c.countries[id].owned && (c.countries[id].tag == "ENG" || c.countries[id].tag == "VEN" || c.countries[id].tag == "GEN" || c.countries[id].tag == "MNG"))
								study_report << " " << c.countries[id].tag << "=" << preview_governing_used(c, id) << "/" << preview_governing_capacity(c.countries[id]);
						study_report << "\n";
						study_report << "reform_progress_3_months:";
						for(size_t i = 0; i < top.size() && i < 8; ++i) study_report << " " << top[i].second << "x" << top[i].first;
						study_report << "\n";
					}
					preview_start_validate_reforms(c);
					preview_aggregate_economy(c);
					preview_update_liberty_desire(c); // as the main start (Harbor #489)
					for(unsigned id = 1; id < c.countries.size(); ++id) if(c.countries[id].owned || preview_special_startup_tag(c.countries[id].tag)) preview_fire_on_action(c, "on_startup", id, &dice);
				}
				std::array<double, 3> part_ms{};
				// As the game's start and monthly updates do: the great powers and trading bonuses.
				preview_rank_great_powers(c);
				preview_trading_bonus_month(c);
				if(!c.cardinals_placed) preview_start_cardinals(c);
				{
					std::mt19937 personality_dice{5u};
					preview_ruler_personalities_month(c, personality_dice);
					std::map<std::string, int> counts; size_t rulers = 0, total = 0;
					for(auto const& k : c.countries) if(k.owned && !k.ruler.empty()) { ++rulers; total += k.ruler_personalities.size(); for(auto const& x : k.ruler_personalities) ++counts[x]; }
					std::vector<std::pair<int, std::string>> top;
					for(auto const& [k, n] : counts) top.emplace_back(n, k);
					std::ranges::sort(top, std::greater<>{});
					study_report << "ruler_personalities rulers=" << rulers << " total=" << total;
					for(size_t i = 0; i < top.size() && i < 12; ++i) study_report << " " << top[i].second << "=" << top[i].first;
					study_report << "\n";
				}
				study_report << "cardinals";
				for(const auto p : c.cardinals) study_report << " " << c.countries[c.owners[p]].tag << ":" << c.province_profiles[p].original_id;
				study_report << "\n";
				{ // Ten years of cardinals (preview_cardinals_year); restored.
					const auto saved = c.cardinals;
					std::mt19937 cardinal_dice{11u};
					for(int y = 0; y < 10; ++y) preview_cardinals_year(c, cardinal_dice);
					std::map<std::string, int> per;
					for(const auto p : c.cardinals) ++per[c.countries[c.owners[p]].tag];
					study_report << "cardinals_10_years count=" << c.cardinals.size();
					for(auto const& [t, n] : per) study_report << " " << t << "=" << n;
					study_report << "\n";
					c.cardinals = saved;
				}
				const preview_day start_day = c.today;
				study_report << "imperial_authority_month_at_start=" << preview_imperial_authority_month(c) << " (the saves: 0.214)\n";
				if(const auto hab = c.tag_index.find("HAB"); hab != c.tag_index.end())
					study_report << "HAB max_manpower=" << c.countries[hab->second].economy.max_manpower << " land_force_limit=" << c.countries[hab->second].economy.land_force_limit
						<< " monthly_tax=" << c.countries[hab->second].economy.monthly_tax << " (1444 save: max_manpower 66106)\n";
				std::unordered_map<std::string, unsigned> fired;
				std::unordered_map<std::string, size_t> undecided;
				preview_undecided_keys = &undecided;
				std::unordered_map<std::string, size_t> unhandled_effects;
				preview_unhandled_effects = &unhandled_effects;
				for(int month = 1; month <= 12; ++month) {
					const auto t1 = std::chrono::steady_clock::now();
					c.today = preview_day(start_day + month * 30);
					const int year = 1444 + (month + 10) / 12;
					for(unsigned id = 1; id < c.countries.size(); ++id) {
						if(!c.countries[id].owned) continue;
						auto ta = std::chrono::steady_clock::now();
						preview_roll_events(c, id, year, dice);
						auto tb = std::chrono::steady_clock::now();
						preview_run_pulses(c, id, unsigned(month), year, dice);
						auto tc = std::chrono::steady_clock::now();
						preview_roll_province_events(c, id, year, dice);
						auto td = std::chrono::steady_clock::now();
						part_ms[0] += std::chrono::duration<double, std::milli>(tb - ta).count();
						part_ms[1] += std::chrono::duration<double, std::milli>(tc - tb).count();
						part_ms[2] += std::chrono::duration<double, std::milli>(td - tc).count();
					}
					roll_ms += double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t1).count()) / 1000.0;
					for(auto const& e : c.ai_events) ++fired[e.id];
					preview_run_ai_events(c, year, dice);
					for(auto const& [p, to] : c.pending_cessions) {
						if(p >= c.owners.size()) continue;
						if(const auto from = c.owners[p]; from && from < c.countries.size()) --c.countries[from].owned;
						c.owners[p] = to; c.controllers[p] = to; ++c.countries[to].owned;
					}
					c.pending_cessions.clear();
				}
				std::vector<std::pair<unsigned, std::string>> top;
				for(auto const& [id, n] : fired) top.emplace_back(n, id);
				std::ranges::sort(top, std::greater{});
				study_report << "reform_desire_after_ai_year=" << c.reform_desire << "\n";
				study_report << "imperial_authority_month=" << preview_imperial_authority_month(c) << " (1444 save 20.000 -> 1445.2.2 20.642: 0.214 a month)\n";
				study_report << "ai_events year: run=" << c.ai_events_run << " unhandled_effects=" << c.ai_events_unhandled << " left=" << c.ai_events.size() <<
					" roll_ms_per_month=" << roll_ms / 12 << " (country " << part_ms[0] / 12 << " pulses " << part_ms[1] / 12 << " province " << part_ms[2] / 12 << ")" << " total_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() << " top:";
				for(size_t k = 0; k < top.size() && k < 10; ++k) study_report << " " << top[k].second << "=" << top[k].first;
				preview_undecided_keys = nullptr;
				{
					std::vector<std::pair<size_t, std::string>> keys;
					for(auto const& [k, n] : undecided) keys.emplace_back(n, k);
					std::ranges::sort(keys, std::greater{});
					preview_unhandled_effects = nullptr;
					std::vector<std::pair<size_t, std::string>> effects;
					for(auto const& [k, n] : unhandled_effects) effects.emplace_back(n, k);
					std::ranges::sort(effects, std::greater{});
					std::string effect_text = " | unhandled effects:";
					for(size_t k = 0; k < effects.size() && k < 30; ++k) effect_text += " " + effects[k].second + "=" + std::to_string(effects[k].first);
					study_report << effect_text << " | undecided:";
					for(size_t k = 0; k < keys.size() && k < 40; ++k) study_report << " " << keys[k].second << "=" << keys[k].first;
				}
				study_report << "\n";
				data.catalog = std::move(backup);
			}
			return 0;
		}
		if(frontend_ui && verify) {
			// MERCATOR_DECISION_AUDIT=<file>: every decision checked on a copy of the start (preview_audit_decisions): where
			// it is potential, whether allow holds, and the conditions left undecided and effects not handled.
			if(char path[512] = {}; GetEnvironmentVariableA("MERCATOR_DECISION_AUDIT", path, sizeof(path))) {
				auto copy = data.catalog;
				const auto rows = preview_audit_decisions(copy, int((copy.start_days + copy.today) / 365));
				std::map<std::string, std::pair<size_t, std::string>> undecided_by, unhandled_by; // key -> decisions, an example
				size_t applicable = 0, clean = 0, unknown = 0;
				std::ofstream audit(path);
				for(auto const& r : rows) {
					if(r.potential == true) ++applicable;
					if(!r.potential && r.country) ++unknown;
					if(r.country && r.undecided.empty() && r.unhandled.empty()) ++clean;
					for(auto const& [k, n] : r.undecided) { auto& e = undecided_by[k]; if(!e.first++) e.second = r.key; }
					for(auto const& [k, n] : r.unhandled) { auto& e = unhandled_by[k]; if(!e.first++) e.second = r.key; }
				}
				audit << "decisions " << rows.size() << " potential_somewhere " << applicable << " potential_unknown " << unknown
					<< " checked_clean " << clean << "\n";
				const auto ranked = [&](char const* title, auto const& by) {
					std::vector<std::tuple<size_t, std::string, std::string>> list;
					for(auto const& [k, e] : by) list.emplace_back(e.first, k, e.second);
					std::ranges::sort(list, std::greater{});
					audit << title << " " << list.size() << "\n";
					for(auto const& [n, k, example] : list) audit << "  " << k << " decisions=" << n << " e.g. " << example << "\n";
				};
				ranked("unhandled_effects", unhandled_by);
				ranked("undecided_conditions", undecided_by);
				audit << "per_decision\n";
				for(auto const& r : rows) {
					audit << r.key << " country=" << (r.country && r.country < copy.countries.size() ? copy.countries[r.country].tag : std::string("-"))
						<< " potential=" << (r.potential ? (*r.potential ? "yes" : "no") : "unknown") << " allow=" << (r.allow ? (*r.allow ? "yes" : "no") : "unknown");
					for(auto const& [k, n] : r.unhandled) audit << " !effect:" << k;
					for(auto const& [k, n] : r.undecided) audit << " ?cond:" << k;
					audit << "\n";
				}
			}
			std::ofstream out(report);
			const auto& catalog = data.catalog;
			const auto nation_id = [&](std::string_view tag) {
				const auto found = std::ranges::find(catalog.countries, tag, &preview_country::tag);
				if(found == catalog.countries.end()) throw std::runtime_error("UI fixture country is missing");
				return unsigned(found - catalog.countries.begin());
			};
			const auto france = nation_id("FRA"), england = nation_id("ENG");
			const auto require = [](bool condition, char const* message) {
				if(!condition) throw std::runtime_error(message);
			};
			require(view.frontend.has_campaign_button(), "Installed campaign entry sprite is missing");
			require(view.frontend.has_date_font(), "Installed UI date font is missing");
			require(view.frontend.has_authored_clock(), "Installed campaign clock definitions or assets are missing");
			require(view.frontend.has_native_speed_indicator(), "The installed speed dial is missing its ten frames");
			if(view.frontend.uses_docked_layout())
				require(view.frontend.has_historical_control_art(), "Installed historical HUD materials were not decoded");
			const auto fixture = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = outer size = { x = 100 y = 80 } "
				"containerWindowType = { name = nested orientation = LOWER_RIGHT position = { x = -45 y = -30 } "
				"size = { x = 40 y = 25 } clipping = yes guiButtonType = { name = field position = { x = 25 y = 10 } "
				"size = { x = 30 y = 15 } buttonText = B tooltipText = T } } guiButtonType = { name = field } } }",
				"synthetic-ui"));
			const auto outer = fixture.find(0, "outer"), nested = fixture.find(outer, "nested");
			const auto bound_field = fixture.find(nested, "field");
			require(fixture.widgets[bound_field].parent == nested && fixture.widgets[nested].clip_children &&
				fixture.widgets[bound_field].tooltip == "T" && fixture.widgets[bound_field].text == "B",
				"Ordered nested UI parsing or clipping properties failed");
			const preview_ui_rect clip{0, 0, 200, 160};
			auto test_layout = place_widget(fixture.widgets[nested], {clip, clip}, 2.f, 40, 25);
			require(test_layout.bounds == preview_ui_rect{110, 100, 190, 150}, "Scaled edge anchor produced the wrong coordinates");
			test_layout.clip = intersect(test_layout.bounds, test_layout.clip);
			const auto placed = place_widget(fixture.widgets[bound_field], test_layout, 2.f, 30, 15);
			require(intersect(placed.bounds, placed.clip) == preview_ui_rect{160, 120, 190, 150}, "Nested UI clipping failed");
			require(view.panel == nullptr && GetWindow(view.hwnd, GW_CHILD) == nullptr, "UI preview created a legacy child panel");
			const auto click = [&](POINT p) {
				SendMessageW(view.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
				SendMessageW(view.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
			};
			const auto size = parity_capture_size();
			struct ui_test_layout { glm::ivec2 dimensions; UINT dpi; };
			// MERCATOR_UI_TEST_DPI overrides the 3440x1440 layout's DPI (96 draws it at the game's 1:1 scale, for comparing
			// its captures with EU4's).
			UINT wide_dpi = 144;
			if(wchar_t text[16]{}; GetEnvironmentVariableW(L"MERCATOR_UI_TEST_DPI", text, 16) > 0)
				if(const int requested = _wtoi(text); requested >= 72 && requested <= 288) wide_dpi = UINT(requested);
			const std::array layouts{ui_test_layout{{1920, 1080}, 96}, ui_test_layout{{2560, 1440}, 120},
				ui_test_layout{{3440, 1440}, wide_dpi}, ui_test_layout{{1100, 590}, 96}};
			std::vector<preview_army> parked_armies;
			decltype(data.catalog.pending_events) parked_events;
			const auto verify_layout = [&](ui_test_layout const& layout) {
				parity_framebuffer target;
				target.resize(view, layout.dimensions);
				view.frontend.resize(view.width, view.height, layout.dpi);
				// EU4's main menu comes first: captured, then Single Player opens the country selection.
				view.open_main_menu();
				view.draw();
				if(view.frontend.in_main_menu()) {
					view.capture(output.parent_path() / (output.stem().wstring() + L"-" + std::to_wstring(view.width) + L"x" +
						std::to_wstring(view.height) + L"-main-menu.bmp"));
					const auto single = view.frontend.point({preview_ui_action::single_player});
					require(single.has_value(), "The main menu has no Single Player button");
					require(!view.frontend.point({preview_ui_action::campaign}).has_value(), "The main menu shows the lobby's Play");
					click(*single);
					require(!view.frontend.in_main_menu(), "Single Player did not open the country selection");
					view.draw();
					view.capture(output.parent_path() / (output.stem().wstring() + L"-" + std::to_wstring(view.width) + L"x" +
						std::to_wstring(view.height) + L"-lobby.bmp"));
					require(view.frontend.point({preview_ui_action::main_menu}).has_value(), "The country selection has no Back to the main menu");
				}
				view.choose_country(england);
				view.draw();
				require(view.frontend.has_flag(), "The installed English flag did not load");
				// EU4's lobby lists bookmarks; Mercator's nation list is behind Find. A replacement layout (MERCATOR_UI_LAYOUT)
				// without a Find button shows its list directly.
				const auto find = view.frontend.widget_point("lobby_find_button");
				const auto toggle_find = [&] { if(find) { click(*find); view.draw(); } };
				if(find) {
					require(catalog.bookmarks.empty() || view.frontend.widget_point("lobby_bookmark_title").has_value(),
						"The country selection lists no bookmarks");
					require(!view.frontend.widget_point("lobby_countries").has_value(), "The nation list shows before Find");
					toggle_find();
					require(view.frontend.widget_point("lobby_countries").has_value(), "Find did not open the nation list");
				}
				const auto retain = view.selected;
				// The country selection is either the authored lobby (mercator_lobby) or the drawn rail.
				const auto panel_point = view.frontend.widget_point("lobby_date_background").value_or(POINT{12, 12});
				click(panel_point);
				require(view.country == england && view.selected == retain, "A panel click reached the map");
				const auto zoom = state.map_state.zoom;
				const auto scroll = view.frontend.scroll_origin();
				POINT wheel = view.frontend.widget_point("lobby_countries").value_or(POINT{view.frontend.width() / 2, view.height - 80});
				ClientToScreen(view.hwnd, &wheel);
				SendMessageW(view.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), MAKELPARAM(wheel.x, wheel.y));
				require(state.map_state.zoom == zoom && view.frontend.scroll_origin() != scroll, "Country list scroll reached the map");
				const auto& historical = catalog.countries[france];
				state.map_state.pos = historical.position;
				const auto capital = view.screen(historical.position.x, historical.position.y);
				toggle_find(); // the nation list may cover the capital in a small window
				require(!view.frontend.covers(capital.x, capital.y), "UI covers the map test coordinate");
				click(capital);
				require(view.country == france && view.selected == historical.capital && state.map_state.zoom == zoom,
					"Map selection did not update the UI at the original zoom");
				toggle_find();
				view.draw();
				const auto row = view.frontend.point({preview_ui_action::country, france});
				if(!row) throw std::runtime_error("The selected country is missing from the list (country rows: " +
					std::to_string(view.frontend.target_count(preview_ui_action::country)) + ", tooltips " +
					std::to_string(view.frontend.target_count(preview_ui_action::tooltip)) + ", campaign " +
					std::to_string(view.frontend.target_count(preview_ui_action::campaign)) + ", fit " +
					std::to_string(view.frontend.target_count(preview_ui_action::fit)) + ", authored " +
					std::to_string(view.frontend.widget_point("lobby_country_row_name").has_value()) + ", scroll " +
					std::to_string(view.frontend.scroll_origin()) + ")");
				state.map_state.pos = catalog.countries[england].position;
				click(*row);
				require(view.country == france && state.map_state.pos == view.capital_camera_target(france),
					"Country list did not focus the map on the selected capital");
				// Great projects stand at the start: vanilla's Hagia Sophia (start 151, date 537, starting_tier 2).
				if(!data.synthetic) {
					const auto constantinople = std::ranges::find_if(catalog.province_profiles, [](auto const& p) { return p.original_id == 151; });
					require(constantinople != catalog.province_profiles.end() &&
						std::ranges::find(constantinople->great_projects, std::pair<std::string, int>{"hagia_sophia", 2}) != constantinople->great_projects.end(),
						"Hagia Sophia is not in Constantinople at tier 2 at the start");
				}
				if(find) {
					toggle_find();
					require(!view.frontend.widget_point("lobby_countries").has_value(), "Find did not close the nation list");
				}

				view.fit();
				view.draw();
				// EU4's country selection has no clock (frontend.gui lobby has no speed controls); time starts in the game.
				require(!view.frontend.point({preview_ui_action::calendar}) && !view.frontend.point({preview_ui_action::faster}),
					"The country selection shows a clock EU4's lobby lacks");
				view.choose_country(france);
				view.draw();
				{
					// The UI surface must reach the framebuffer: a panel pixel changes when the UI is hidden.
					const auto probe = view.frontend.widget_point("lobby_left_panel").value_or(POINT{2, view.height - 3});
					std::array<unsigned char, 4> with_ui{}, without_ui{};
					glReadPixels(probe.x, view.height - 1 - probe.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, with_ui.data());
					view.frontend.active = false;
					view.draw();
					glReadPixels(probe.x, view.height - 1 - probe.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, without_ui.data());
					view.frontend.active = true;
					view.frontend.invalidate();
					view.draw();
					require(with_ui != without_ui, "The OpenGL UI panel did not reach the framebuffer");
				}
				auto capture = output;
				if(!size) capture = output.parent_path() / (output.stem().wstring() + L"-" +
					std::to_wstring(view.width) + L"x" + std::to_wstring(view.height) + L".bmp");
				view.capture(capture);
				const auto campaign = view.frontend.point({preview_ui_action::campaign});
				require(campaign.has_value(), "Campaign control is missing");
				click(*campaign);
				require(!view.clock.running && view.frontend.playing_country() == france, "Campaign preview did not enter paused");
				view.draw();
				if(view.frontend.uses_docked_layout()) {
					require(view.frontend.covers(45, 45) && !view.frontend.covers(view.width / 2, view.height / 4),
						"The floating HUD obscured map input outside its windows");
					// EU4's top bar has no exit control (topbar.gui: open_build_interface_button sits where Mercator's exit was);
					// leaving the campaign is the in-game menu's (checked with the menu below).
					require(!view.frontend.point({preview_ui_action::back}).has_value(), "The historical HUD shows an exit control EU4 lacks");
					require(view.frontend.covers(view.width - int(layout.dpi / 2), MulDiv(122, int(layout.dpi), 96)),
						"The native-art outliner does not occupy its upper-right layout bounds");
				}
				const auto faster = view.frontend.point({preview_ui_action::faster});
				require(faster.has_value(), "Authored speed button has no hit rectangle");
				click(*faster);
				require(view.clock.speed == 2, "The authored speed button did not change calendar speed");
				const auto pause = view.frontend.point({preview_ui_action::calendar});
				require(pause && pause->x > view.width * 3 / 4 && pause->y < view.height / 4 && faster->x > pause->x && faster->y < view.height / 4,
					"The campaign clock and speed controls are outside the upper right");
				require(view.frontend.covers(view.width - 1, 0), "The clock left a gutter along the client edges");
				require(!view.clock.running, "The calendar was already running before the keyboard focus check");
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_TAB, 0);
				if(const auto focused = view.frontend.focused_action(); focused.action != preview_ui_action::calendar)
					throw std::runtime_error("Keyboard focus landed on action " + std::to_string(int(focused.action)) +
						" instead of the authored date control");
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_RETURN, 0);
				require(view.clock.running, "Keyboard focus did not activate the authored date control");
				click(*pause);
				require(!view.clock.running, "The authored date button did not pause the calendar");
				for(unsigned speed = 3; speed <= preview_clock::max_speed; ++speed) click(*faster);
				view.draw();
				require(view.clock.speed == preview_clock::max_speed && !view.frontend.point({preview_ui_action::faster}),
					"The campaign HUD did not expose the fifth calendar speed");
				{
					const auto list_scroll = view.frontend.scroll_origin();
					const auto clock_zoom = state.map_state.zoom;
					POINT clock_wheel = *pause;
					ClientToScreen(view.hwnd, &clock_wheel);
					SendMessageW(view.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), MAKELPARAM(clock_wheel.x, clock_wheel.y));
					require(view.frontend.scroll_origin() == list_scroll && state.map_state.zoom == clock_zoom,
						"Wheel input over the clock changed a list or the map zoom");
					const auto date = state.current_date;
					click(*pause);
					view.update_calendar(preview_clock::duration::zero());
					require(view.clock.running && state.current_date > date && state.current_date <= date + preview_clock::fast_days_per_update,
						"Speed five waited for the calendar timer instead of advancing in a bounded batch");
					click(*pause);
					require(!view.clock.running && view.clock.speed == preview_clock::max_speed, "Pause failed to retain speed five");
				}
				if(view.width == 3440) {
					const auto speed_capture = capture.parent_path() / (capture.stem().wstring() + L"-speed5.bmp");
					view.capture(speed_capture);
				}
				const auto campaign_slower = view.frontend.point({preview_ui_action::slower});
				require(campaign_slower.has_value(), "Speed five cannot be reduced from the campaign HUD");
				for(unsigned speed = preview_clock::max_speed; speed > 2; --speed) click(*campaign_slower);
				require(view.clock.speed == 2 && !view.clock.running, "Reducing speed five changed the paused state");
				const auto navigation = view.frontend.point({preview_ui_action::minimap});
				require(navigation.has_value() && view.frontend.covers(navigation->x, navigation->y),
					"Minimap is missing or failed to take input");
				require(view.frontend.covers(view.width - 1, view.height - 1),
					"The navigation panel left a gutter along the client edges");
				const auto center = view.frontend.minimap_position(navigation->x, navigation->y);
				require(center && glm::length(*center - glm::vec2(.5f)) < .02f, "Minimap center did not map to world center");
				const auto selected_before_pan = view.selected;
				const auto zoom_before_pan = state.map_state.zoom;
				click(*navigation);
				require(state.map_state.pos == *center && state.map_state.zoom == zoom_before_pan && view.selected == selected_before_pan,
					"Minimap click changed province selection or zoom");
				SendMessageW(view.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(navigation->x, navigation->y));
				SendMessageW(view.hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(navigation->x + 2000, navigation->y - 2000));
				SendMessageW(view.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(navigation->x, navigation->y));
				require(state.map_state.pos.x > .98f && state.map_state.pos.x < 1.f && state.map_state.pos.y < .02f,
					"Minimap drag clipped incorrectly at the top-right world corner");
				const auto zoom_in = view.frontend.point({preview_ui_action::zoom_in});
				const auto zoom_out = view.frontend.point({preview_ui_action::zoom_out});
				require(zoom_in && zoom_out, "Authored minimap zoom controls are missing");
				click(*zoom_in);
				require(state.map_state.zoom > zoom_before_pan, "Minimap zoom-in did not change zoom");
				click(*zoom_out);
				require(std::abs(state.map_state.zoom - zoom_before_pan) < .001f, "Minimap zoom-out did not restore zoom");
				for(const auto expected_mode : {preview_map_mode::religions, preview_map_mode::trade, preview_map_mode::political}) {
					view.draw();
					unsigned slot = 0;
					while(slot < view.frontend.slot_modes.size() && (!view.frontend.eu4_map_mode_of(view.frontend.slot_shows(slot)) ||
							view.frontend.eu4_map_mode_of(view.frontend.slot_shows(slot))->mode != expected_mode)) ++slot;
					const auto mapmode = view.frontend.point({preview_ui_action::map_mode_slot, slot});
					require(mapmode.has_value(), "Authored map-mode button is missing");
					click(*mapmode);
					require(view.map_mode == expected_mode && view.selected == selected_before_pan,
						"Authored map-mode button changed the wrong mode or interfered with picking");
				}
				{
					// The political category's list (mapmode_list_window) shows a mode; a mode added to a slot makes the slot
					// cycle between its modes.
					auto& f = view.frontend;
					view.draw();
					const auto category = f.point({preview_ui_action::map_mode_category, 1u | 0x10u});
					require(category.has_value(), "The political map mode category button is missing");
					click(*category);
					view.draw();
					const auto culture = f.point({preview_ui_action::map_mode_pick, 11u});
					require(f.mapmode_list == (1u | 0x10u) && culture.has_value(), "The political category list does not offer culture");
					click(*culture);
					require(view.map_mode == preview_map_mode::cultures, "Picking culture from the category list did not show it");
					f.open_mapmode_list(0x40, 1, false);
					view.draw();
					const auto add_culture = f.point({preview_ui_action::map_mode_pick, 11u});
					require(add_culture.has_value(), "The add list does not offer culture");
					click(*add_culture);
					require(f.slot_modes[1] == std::vector<unsigned>{1, 11} && f.mapmode_list == 0x20, "Culture was not added to the political slot");
					view.draw();
					click(*f.point({preview_ui_action::map_mode_slot, 1u}));
					require(view.map_mode == preview_map_mode::political, "A slot holding two modes did not cycle to the next");
					f.slot_modes[1] = {1};
					f.slot_shown[1] = 0;
					f.close_mapmode_list();
					view.draw();
				}
				{
					// Trade boats: 1 to 8 a route (FUN_1413f6bf0), each with a flag, and they sail.
					size_t boats = 0, flagged = 0, too_many = 0;
					for(auto const& route : view.trade_boats.routes) {
						boats += route.boats.size();
						too_many += route.boats.size() > 8;
						for(auto const& boat : route.boats) flagged += boat.flag_country != 0;
					}
					require(boats > 100 && flagged == boats && !too_many, "Trade boats were not placed on the routes as EU4 places them");
					auto& route = *std::ranges::find_if(view.trade_boats.routes, [](auto const& r) { return !r.boats.empty(); });
					const auto before = route.boats.front().position;
					for(int i = 0; i < 30; ++i) view.trade_boats.step(.1f, view.relief.heights, view.state.map_state.map_data.size_x,
						view.state.map_state.map_data.size_y);
					require(route.boats.front().position != before || route.boats.front().turning, "Trade boats did not move");
					// Drawn from the start where the player sees (France: a few at the start camera).
					view.draw();
					require(view.trade_boat_probe.boats > 0 && view.trade_boat_probe.routes, "No trade boat is in the player's sight");
					// Every boat sits on its route's drawn curve (the ribbon samples the same Catmull-Rom segments, 1 .. n-3).
					{
						float worst = 0.f;
						for(auto const& r : view.trade_boats.routes) {
							const int n = int(r.points.size());
							for(auto const& b : r.boats) {
								float best = std::numeric_limits<float>::max();
								for(int i = 1; i + 2 < n; ++i)
									for(int k = 0; k <= 512; ++k) {
										const auto c = preview_trade_routes::catmull_rom(r.points[i - 1], r.points[i], r.points[i + 1], r.points[i + 2], float(k) / 512.f);
										best = std::min(best, glm::length(glm::vec2(c.x - b.position.x, c.z - b.position.z)));
									}
								worst = std::max(worst, best);
							}
						}
						require(worst < 2.f, "A trade boat left its route's curve");
					}
					// Unit counters leave past EU4's map icon depth (FUN_14132e300, 0.995): France's start army keeps its
					// counter at the start camera and loses it at the camera's ceiling (CAMERA_MAX_HEIGHT).
					if(view.eu4_camera_height()) {
						const auto own = std::ranges::find_if(view.data.catalog.armies, [&](auto const& a) {
							return !a.navy && !a.units.empty() && a.owner == view.frontend.playing_country(); });
						if(own != view.data.catalog.armies.end()) {
							const float start_zoom = view.state.map_state.zoom;
							const glm::vec2 start_pos = view.state.map_state.pos;
							view.state.map_state.pos = view.army_visual_at(*own);
							require(view.counter_in_depth(view.army_visual_at(*own), view.camera_pose()), "A unit counter was cut at the start camera");
							const float ceiling = float(view.data.catalog.defines.get("NGraphics.CAMERA_MAX_HEIGHT", 3000.0));
							view.state.map_state.zoom = float(view.state.map_state.map_data.size_y) / (2.f * preview_camera::eu4_tan_half_fov * ceiling);
							require(!view.counter_in_depth(view.army_visual_at(*own), view.camera_pose()), "Unit counters stayed at the highest camera");
							view.state.map_state.zoom = start_zoom;
							view.state.map_state.pos = start_pos;
						}
					}
					require(view.data.catalog.trade_boat_models[0] != UINT_MAX && view.data.catalog.trade_boat_models[1] != UINT_MAX,
						"The trade boat and cart models did not resolve");
					// The trade node markers: one per node (FUN_14132b650), the buoy at sea and the land marker inland.
					const auto mode_before = view.map_mode;
					view.select_map_mode(preview_map_mode::trade);
					view.draw();
					const auto markers = view.trade_node_markers;
					view.select_map_mode(mode_before);
					const auto sea_markers = std::ranges::count_if(markers, [&](auto const& m) { return m.model == view.data.catalog.trade_node_models[0]; });
					require(markers.size() + 2 >= view.data.catalog.trade_node_location.size() && sea_markers > 0 && sea_markers < std::ptrdiff_t(markers.size()),
						"The trade node markers were not placed at every node");
				}
				if(view.width == 3440) {
					// The map modes at EU4's start camera, to compare with the live captures (D:/eu4_ui_runs/mm_*.png), with the start
					// armies on the map as in EU4's (an earlier layout parked them for its province clicks).
					const bool mapmode_armies = !parked_armies.empty();
					if(mapmode_armies) data.catalog.armies = std::move(parked_armies);
					const bool sites_before = std::exchange(view.sites, true);
					view.choose_country(france);
					for(const auto mode : {preview_map_mode::empire, preview_map_mode::relations, preview_map_mode::coalition, preview_map_mode::institutions,
						preview_map_mode::dynasty, preview_map_mode::religions, preview_map_mode::cultures, preview_map_mode::trade,
						preview_map_mode::goods, preview_map_mode::devastation, preview_map_mode::political}) {
						view.select_map_mode(mode);
						view.draw();
						// Political too, now with France as the player (the run's first capture has no country, so no fog).
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-" + std::to_wstring(unsigned(mode)) + L".bmp"));
					}
					// The trade mode up close, at the English Channel node: the buoy, the trade boats and the node panel.
					if(const auto channel = std::ranges::find_if(data.catalog.trade_node_names, [](auto const& n) { return n == L"english_channel"; }); channel != data.catalog.trade_node_names.end()) {
						const auto node = size_t(channel - data.catalog.trade_node_names.begin());
						const auto original = node < data.catalog.trade_node_location.size() ? data.catalog.trade_node_location[node] : 0u;
						if(original < data.catalog.trade_positions.size() && data.catalog.trade_positions[original].x >= 0.f) {
							const auto camera_before = state.map_state.pos;
							const auto zoom_before = state.map_state.zoom;
							view.select_map_mode(preview_map_mode::trade);
							state.map_state.pos = data.catalog.trade_positions[original] /
								glm::vec2(float(state.map_state.map_data.size_x), float(state.map_state.map_data.size_y));
							for(float level : {9.f, 20.f}) {
								state.map_state.zoom = level;
								for(int frame = 0; frame < 3; ++frame) view.draw();
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-trade-close-" + std::to_wstring(int(level)) + L".bmp"));
							}
							state.map_state.pos = camera_before;
							state.map_state.zoom = zoom_before;
							view.select_map_mode(preview_map_mode::political);
						}
					}
					if(mapmode_armies) parked_armies = std::exchange(data.catalog.armies, {});
					view.sites = sites_before;
				}
				const auto& other = catalog.countries[england];
				state.map_state.pos = other.position;
				const auto london = view.screen(other.position.x, other.position.y);
				// An army standing on the clicked point takes the click and opens the troop panel.
				if(view.army_at(london.x, london.y) >= 0) {
					click(london);
					require(view.selected_army >= 0 && view.frontend.selected_army == view.selected_army, "Clicking an army did not select it");
				}
				// Without armies the same click inspects the province; the remaining checks pick provinces, so the armies stay
				// parked until every layout is verified.
				if(!data.catalog.armies.empty()) parked_armies = std::exchange(data.catalog.armies, {});
				// France's on_startup event (flavor_fra.206, as in EU4) waits as a popup, which takes map clicks until it is
				// answered; it is set aside while the map is checked.
				if(!data.catalog.pending_events.empty()) {
					require(parked_events.empty() || std::ranges::any_of(data.catalog.pending_events, [](auto const& e) { return e.id == "flavor_fra.206"; }) ||
						std::ranges::any_of(parked_events, [](auto const& e) { return e.id == "flavor_fra.206"; }), "France's on_startup event is missing");
					for(auto& e : std::exchange(data.catalog.pending_events, {})) parked_events.push_back(std::move(e));
					view.update_label();
					view.draw();
				}
				click(london);
				require(view.selected_army < 0, "A province click kept the army selected");
				require(view.frontend.playing_country() == france && view.country == france && view.selected == other.capital,
					"Inspecting foreign land changed the active campaign country");
				view.draw();
				// The country summary panel is gone; the inspector switch now lives in the province window.
				const auto inspector = view.frontend.point({preview_ui_action::inspect});
				require(inspector.has_value(), "External campaign inspector action was not rendered or bound");
				out << "inspector_button=" << inspector->x << ',' << inspector->y << '\n';
				const auto campaign_capture = capture.parent_path() / (capture.stem().wstring() + L"-campaign.bmp");
				view.capture(campaign_capture);
				// The message log (menubar.gui messagelog_window): a REVOLT line for the player is painted at the screen's bottom.
				{
					require(view.data.catalog.message_types.size() > 100 && view.data.catalog.message_types.at("REVOLT").log &&
						!view.data.catalog.message_types.at("ENDOFWARPOPUP").log, "interface/messagetypes.txt was not read");
					auto& log = view.data.catalog.message_log;
					const auto saved = log;
					log.push_back({0, unsigned(france), "REVOLT", L"French Noble Rebels are revolting in Paris!", uint16_t(other.capital)});
					view.draw();
					require(view.frontend.message_log_painted(), "The message log was not painted with a message for the player");
					view.capture(capture.parent_path() / (capture.stem().wstring() + L"-messagelog.bmp"));
					// The wheel over the log scrolls back through older lines and leaves the map's zoom alone.
					for(int i = 0; i < 5; ++i) log.push_back({0, unsigned(france), "REVOLT", L"Older line " + std::to_wstring(i), 0});
					view.draw();
					const auto log_zoom = state.map_state.zoom;
					POINT log_wheel{(view.frontend.message_log_rect.left + view.frontend.message_log_rect.right) / 2,
						(view.frontend.message_log_rect.top + view.frontend.message_log_rect.bottom) / 2};
					ClientToScreen(view.hwnd, &log_wheel);
					SendMessageW(view.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(log_wheel.x, log_wheel.y));
					view.draw();
					require(view.frontend.message_log_scroll == 1 && state.map_state.zoom == log_zoom, "The wheel did not scroll the message log");
					view.frontend.message_log_scroll = 0;
					// The combat filter (messagecat_combat, msg_icontype combat) hides REVOLT lines; clicking it again shows them.
					require(view.frontend.message_log_boxes.size() == 6, "The message log's filter checkboxes were not drawn");
					const auto combat = view.frontend.message_log_boxes.front().first;
					const auto press = [&](RECT const& r) {
						const LPARAM at = MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2);
						SendMessageW(view.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, at);
						SendMessageW(view.hwnd, WM_LBUTTONUP, 0, at);
						view.draw();
					};
					press(combat);
					require(view.frontend.message_log_hidden[0], "The combat filter did not toggle");
					view.capture(capture.parent_path() / (capture.stem().wstring() + L"-messagelog-filtered.bmp"));
					press(view.frontend.message_log_boxes.front().first);
					require(!view.frontend.message_log_hidden[0], "The combat filter did not toggle back");
					log = saved;
					// A popup = yes message opens EU4's DefaultPopup; Enter (CenterOK's RETURN) closes it.
					{
						auto& popups = view.data.catalog.message_popups;
						const auto saved_popups = popups;
						popups.clear();
						preview_log_message(view.data.catalog, unsigned(france), "MILALLACCEPT", L"", 0, {{L"$RECIPIENT$", other.name}}, unsigned(england));
						view.frontend.invalidate();
						view.draw();
						require(popups.size() == 1, "A MILALLACCEPT popup was not queued");
						require(view.frontend.message_popup_shown, "A MILALLACCEPT popup was not shown");
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-message-popup.bmp"));
						// The Settings button opens MessageSettingWindow for MILALLACCEPT; unticking "Open popup window" and OK
						// stops its popups; Escape would have dropped the edit.
						if(catalog.interface_layouts.at("mercator_campaign").find(0, "message_settings_window")) {
							const auto settings = view.frontend.point({preview_ui_action::message_settings_open});
							require(settings.has_value(), "The message popup has no Settings button");
							click(*settings);
							view.draw();
							require(view.frontend.message_settings_type == "MILALLACCEPT" && view.frontend.message_settings_edit[1], "Settings did not open for the popup's type");
							const auto popup_box = view.frontend.point({preview_ui_action::message_settings_toggle, 2});
							require(popup_box.has_value(), "The settings window has no popup checkbox");
							click(*popup_box);
							view.draw();
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-message-settings.bmp"));
							SendMessageW(view.hwnd, WM_KEYDOWN, VK_RETURN, 0);
							view.draw();
							require(view.frontend.message_settings_type.empty() && !view.data.catalog.message_types.at("MILALLACCEPT").popup && view.frontend.message_popup_shown,
								"Settings' OK did not turn MILALLACCEPT's popup off");
							const auto saved_settings = preview_read_graphics_settings(view.graphics_settings_path);
							require(saved_settings.messages.contains("MILALLACCEPT") && !saved_settings.messages.at("MILALLACCEPT")[1],
								"The message setting was not saved to mercator_settings.txt");
							view.data.catalog.message_types.at("MILALLACCEPT").popup = true;
							view.graphics.messages.erase("MILALLACCEPT"); // the next run starts from messagetypes.txt again
							preview_write_graphics_settings(view.graphics_settings_path, view.graphics);
							// "Popup and Pause": a pausing type's popup stops the running clock.
							view.data.catalog.message_types.at("MILALLACCEPT").pause = true;
							view.clock.pause(false);
							preview_log_message(view.data.catalog, unsigned(france), "MILALLACCEPT", L"", 0, {{L"$RECIPIENT$", other.name}}, unsigned(england));
							view.apply_day_effects();
							require(!view.clock.running, "A Popup and Pause message did not pause the game");
							view.data.catalog.message_types.at("MILALLACCEPT").pause = false;
							// "Show on map": REVOLT's "Revolt!" over the province.
							if(view.data.catalog.message_types.contains("REVOLT") && !preview_localised(view.data.catalog, "REVOLT_MAP").empty()) {
								preview_log_message(view.data.catalog, unsigned(france), "REVOLT", L"", uint16_t(view.data.catalog.countries[france].capital));
								view.draw();
								require(std::ranges::any_of(view.frontend.map_texts, [](auto const& t) { return t.text == L"Revolt!"; }), "REVOLT did not show Revolt! on the map");
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-map-text.bmp"));
							}
							// The state view's prosperity gauge: Paris's state at 60, its bar filled to 60%.
							{
								auto& cat = view.data.catalog;
								const auto paris = cat.countries[france].capital;
								const auto key = cat.province_profiles[paris].area_key + "|" + std::to_string(unsigned(france));
								const bool had_state = cat.states.contains(key);
								cat.states[key] = true;
								cat.state_prosperity[key] = 60.0;
								const auto before = view.selected;
								view.selected = paris;
								view.frontend.show_province();
								view.activate_ui({preview_ui_action::area_view, 1});
								view.draw();
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-area-prosperity.bmp"));
								view.activate_ui({preview_ui_action::area_view, 0});
								// The province window's great projects (provinceview.gui great_projects_window): one row per project in
								// Paris, the upgrade started from the first row's button with its price paid, its progress bar shown.
								{
									auto const& paris_projects = cat.province_profiles[paris].great_projects;
									view.draw();
									require(view.frontend.great_project_rows.size() == paris_projects.size(), "The province window does not list each great project");
									if(!paris_projects.empty() && paris_projects.front().second < 3) {
										auto& treasury = cat.countries[france].military.treasury;
										const double saved_treasury = treasury;
										treasury = 100000.0;
										const auto first = paris_projects.front().first;
										const double price = preview_great_project_upgrade_cost(cat, unsigned(france), uint16_t(paris), first, paris_projects.front().second + 1);
										view.activate_ui({preview_ui_action::great_project_upgrade, 1});
										require(preview_great_project_upgrading(cat, uint16_t(paris), first) && treasury == 100000.0 - price,
											"The great project upgrade button did not start a paid upgrade");
										view.activate_ui({preview_ui_action::great_project_boost, 1});
										view.draw();
										auto const& gp_row = view.frontend.great_project_rows.front();
										require(std::ranges::any_of(gp_row, [](auto const& f) { return f.first == "row_gp_upgrading"; }),
											"The great project row does not show the upgrade under way");
										std::fprintf(stderr, "great projects paris=%zu first=%s price=%.3f treasury=%.3f\n", paris_projects.size(), first.c_str(), price, treasury);
										view.capture(capture.parent_path() / (capture.stem().wstring() + L"-great-projects.bmp"));
										std::erase_if(cat.great_project_upgrades, [&](auto const& u) { return u.province == paris; });
										treasury = saved_treasury;
									}
								}
								// The devastation map mode: Paris's prosperous state green, a devastated province red, others grey.
								cat.state_prosperity[key] = 100.0;
								size_t rouen_id = 1;
								while(rouen_id < cat.province_profiles.size() && !(rouen_id < cat.owners.size() && cat.owners[rouen_id] == unsigned(france) &&
									cat.province_profiles[rouen_id].area_key != cat.province_profiles[paris].area_key)) ++rouen_id;
								require(rouen_id < cat.province_profiles.size(), "No French province outside Paris's area");
								const auto* rouen = &rouen_id;
								cat.province_devastation.resize(cat.owners.size(), 0.0);
								const auto saved_devastation = cat.province_devastation[*rouen];
								cat.province_devastation[*rouen] = 50.0;
								view.select_map_mode(preview_map_mode::devastation);
								view.draw();
								auto const& devastation_palette = cat.palettes[unsigned(preview_map_mode::devastation) - 2];
								require(devastation_palette[paris] == view.eu4_float_color(0.2f, 0.85f, 0.2f) &&
									devastation_palette[*rouen] == view.eu4_float_color(0.75f, 0.2f, 0.2f), "The devastation map mode's colours are wrong");
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-devastation.bmp"));
								// Local autonomy: the player's provinces green (0) to yellow (50) to red (100), others grey.
								view.select_map_mode(preview_map_mode::local_autonomy);
								view.draw();
								{
									auto const& autonomy_palette = cat.palettes[unsigned(preview_map_mode::local_autonomy) - 2];
									const float t = float(preview_effective_autonomy(cat, paris) / 100.0);
									const auto expected = t < 0.5f ? view.eu4_float_color(t + t, 1.f, 0.f) : view.eu4_float_color(1.f, 1.f - (t - 0.5f) * 2.f, 0.f);
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									require(autonomy_palette[paris] == expected && english < cat.owners.size() &&
										autonomy_palette[english] == view.eu4_float_color(127.f / 255.f, 127.f / 255.f, 127.f / 255.f), "The local autonomy map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-autonomy.bmp"));
								}
								// Fort level: France's forts green by level / 9, England's (no access, at peace) blue.
								view.select_map_mode(preview_map_mode::fort_level);
								view.draw();
								{
									auto const& fort_palette = cat.palettes[unsigned(preview_map_mode::fort_level) - 2];
									size_t french_fort = 1, english_fort = 1;
									while(french_fort < cat.owners.size() && !(cat.owners[french_fort] == unsigned(france) && cat.province_profiles[french_fort].fort_level > 0)) ++french_fort;
									while(english_fort < cat.owners.size() && !(cat.owners[english_fort] == unsigned(england) && cat.province_profiles[english_fort].fort_level > 0)) ++english_fort;
									require(french_fort < cat.owners.size() && english_fort < cat.owners.size() &&
										fort_palette[french_fort] == view.eu4_float_color(0.2f, float(cat.province_profiles[french_fort].fort_level / 9.0), 0.2f) &&
										(preview_allied(cat, unsigned(france), unsigned(england)) ||
											fort_palette[english_fort] == view.eu4_float_color(0.2f, 0.2f, float(cat.province_profiles[english_fort].fort_level / 9.0))),
										"The fort level map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-fortlevel.bmp"));
								}
								// Unrest: Paris green or yellow-to-red by its unrest, England's provinces grey.
								view.select_map_mode(preview_map_mode::unrest);
								view.draw();
								{
									auto const& unrest_palette = cat.palettes[unsigned(preview_map_mode::unrest) - 2];
									const double u = preview_province_unrest(cat, uint16_t(paris)).total;
									const glm::vec3 c = u > 0.0 ? glm::mix(glm::vec3(0.85f, 0.85f, 0.2f), glm::vec3(0.85f, 0.2f, 0.2f), float(std::min(1.0, u / 20.0))) : glm::vec3(0.15f, 0.9f, 0.15f);
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									require(unrest_palette[paris] == view.eu4_float_color(c.r, c.g, c.b) && unrest_palette[english] == view.eu4_float_color(0.5f, 0.5f, 0.5f),
										"The unrest map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-unrest.bmp"));
								}
								// Supply limit: Paris on the red-yellow-green ramp by its place in the map's range.
								view.select_map_mode(preview_map_mode::supply_limit);
								view.draw();
								{
									auto const& supply_palette = cat.palettes[unsigned(preview_map_mode::supply_limit) - 2];
									int low = 1000, high = -1;
									for(size_t q = 1; q < cat.province_profiles.size() && q < cat.owners.size(); ++q)
										if(cat.province_profiles[q].kind == preview_province_kind::land) {
											const int s = int(preview_supply_limit(cat, uint16_t(q), unsigned(france)));
											low = std::min(low, s); high = std::max(high, s);
										}
									const int paris_supply = int(preview_supply_limit(cat, uint16_t(paris), unsigned(france)));
									require(high > low && supply_palette[paris] == view.supply_color(float(paris_supply - low) / float(high - low)), "The supply limit map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-supply.bmp"));
								}
								// States and territories: Paris (the capital's state) bright green, England's provinces grey.
								view.select_map_mode(preview_map_mode::states);
								view.draw();
								{
									auto const& state_palette = cat.palettes[unsigned(preview_map_mode::states) - 2];
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									require(state_palette[paris] == view.eu4_float_color(0.2f, 0.85f, 0.2f) && state_palette[english] == view.eu4_float_color(0.5f, 0.5f, 0.5f),
										"The states and territories map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-states.bmp"));
								}
								// Manpower: Paris by its manpower in thousands / 5 on the ramp.
								view.select_map_mode(preview_map_mode::manpower);
								view.draw();
								require(cat.palettes[unsigned(preview_map_mode::manpower) - 2][paris] == view.supply_color(float(cat.province_manpower[paris] / 1000.0 / 5.0)),
									"The manpower map mode's colours are wrong");
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-manpower.bmp"));
								// Trade value: Paris by its trade value's band.
								view.select_map_mode(preview_map_mode::trade_value);
								view.draw();
								require(cat.palettes[unsigned(preview_map_mode::trade_value) - 2][paris] == view.trade_value_color(cat.province_trade_value[paris]),
									"The trade value map mode's colours are wrong");
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-tradevalue.bmp"));
								// Rivals: France's own provinces green, England by whether either names the other a rival.
								view.select_map_mode(preview_map_mode::rivals);
								view.draw();
								{
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									auto const& rival_palette = cat.palettes[unsigned(preview_map_mode::rivals) - 2];
									require(rival_palette[paris] == view.eu4_float_color(0.1f, 0.46f, 0.1f) && rival_palette[english] == view.rival_color(unsigned(england)),
										"The rivals map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-rivals.bmp"));
								}
								// Truce: France blue; a truce with England of 7.5 years gives halfway between the define colours.
								{
									const auto saved_truces = cat.truces;
									cat.truces.push_back({unsigned(france), unsigned(england), preview_day(int(cat.today) + 365 * 15 / 2)});
									view.select_map_mode(preview_map_mode::truce);
									view.draw();
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									auto const& truce_palette = cat.palettes[unsigned(preview_map_mode::truce) - 2];
									const auto mid = truce_palette[english];
									require(truce_palette[paris] == view.eu4_float_color(0.f, 0.f, 1.f) && mid == view.truce_color(unsigned(england)) && mid != view.eu4_float_color(0.5f, 0.5f, 0.5f),
										"The truce map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-truce.bmp"));
									cat.truces = saved_truces;
								}
								// Opinion: France blue, England by its opinion of France.
								view.select_map_mode(preview_map_mode::opinion);
								view.draw();
								{
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									auto const& opinion_palette = cat.palettes[unsigned(preview_map_mode::opinion) - 2];
									require(opinion_palette[paris] == view.eu4_float_color(0.f, 0.f, 1.f) && opinion_palette[english] == view.opinion_color(unsigned(england)),
										"The opinion map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-opinion.bmp"));
								}
								// Accepted cultures: Paris (Francien, France's culture) bright green; England's provinces grey.
								view.select_map_mode(preview_map_mode::accepted_cultures);
								view.draw();
								{
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									auto const& culture_palette = cat.palettes[unsigned(preview_map_mode::accepted_cultures) - 2];
									require(culture_palette[paris] == view.eu4_float_color(42 / 255.f, 224 / 255.f, 12 / 255.f) && culture_palette[english] == view.eu4_float_color(127 / 255.f, 127 / 255.f, 127 / 255.f),
										"The accepted cultures map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-cultures.bmp"));
								}
								// Overseas: Paris near (green); a province on another continent beyond OVERSEAS_DISTANCE red.
								view.select_map_mode(preview_map_mode::overseas);
								view.draw();
								{
									size_t distant = 1;
									while(distant < cat.province_profiles.size() && !preview_province_far_overseas(cat, uint16_t(distant), unsigned(france))) ++distant;
									auto const& overseas_palette = cat.palettes[unsigned(preview_map_mode::overseas) - 2];
									require(distant < cat.province_profiles.size() && overseas_palette[paris] == view.eu4_float_color(65 / 255.f, 165 / 255.f, 65 / 255.f) &&
										overseas_palette[distant] == view.eu4_float_color(200 / 255.f, 25 / 255.f, 15 / 255.f), "The overseas map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-overseas.bmp"));
								}
								// Military access: Paris green, an English province grey (France and England are not at war here).
								view.select_map_mode(preview_map_mode::military_access);
								view.draw();
								{
									size_t english = 1;
									while(english < cat.owners.size() && cat.owners[english] != unsigned(england)) ++english;
									auto const& access_palette = cat.palettes[unsigned(preview_map_mode::military_access) - 2];
									require(access_palette[paris] == view.eu4_float_color(0.1f, 0.66f, 0.1f) &&
										access_palette[english] == view.eu4_float_color(preview_at_war(cat, unsigned(france), unsigned(england)) ? 1.f : 0.5f, preview_at_war(cat, unsigned(france), unsigned(england)) ? 0.8f : 0.5f, preview_at_war(cat, unsigned(france), unsigned(england)) ? 0.3f : 0.5f),
										"The military access map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-access.bmp"));
								}
								// Great projects: Paris (Notre-Dame and Versailles at their start tiers) green by the tiers' sum, a
								// province without one grey.
								view.select_map_mode(preview_map_mode::great_projects);
								view.draw();
								{
									int n = 0;
									for(auto const& project : cat.province_profiles[paris].great_projects) n += project.second + 1;
									size_t plain = 1;
									while(plain < cat.province_profiles.size() && (cat.water_province[plain] || !cat.province_profiles[plain].great_projects.empty())) ++plain;
									auto const& projects_palette = cat.palettes[unsigned(preview_map_mode::great_projects) - 2];
									require(n > 0 && projects_palette[paris] == view.eu4_float_color(0.2f, std::min(1.f, float(n) / 10.f + 0.5f), 0.2f) &&
										projects_palette[plain] == view.eu4_float_color(0.5f, 0.5f, 0.5f), "The great projects map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-great-projects.bmp"));
								}
								// Movement arrows: a French army ordered two provinces on shows EU4's moveArrow along its path (the start
								// armies come back from where this part of the run parks them).
								view.select_map_mode(preview_map_mode::countries);
								const bool arrow_armies = cat.armies.empty() && !parked_armies.empty();
								if(arrow_armies) cat.armies = std::move(parked_armies);
								view.instant_arrows = true;
								for(size_t a = 0; a < cat.armies.size(); ++a) {
									auto& army = cat.armies[a];
									if(army.owner != unsigned(france) || army.navy || army.units.empty() || army.location >= cat.neighbors.size()) continue;
									uint16_t arrow_target = 0;
									for(const auto n : cat.neighbors[army.location]) {
										if(cat.water_province[n] || cat.impassable[n]) continue;
										for(const auto m : cat.neighbors[n])
											if(m != army.location && !cat.water_province[m] && !cat.impassable[m] && std::ranges::find(cat.neighbors[army.location], m) == cat.neighbors[army.location].end()) { arrow_target = m; break; }
										if(arrow_target) break;
									}
									if(!arrow_target) continue;
									const auto saved_army = army;
									preview_order_move(cat, unsigned(a), arrow_target, view.map_size_texels());
									require(!army.path.empty(), "The arrow test army got no path");
									army.progress = army.travel_days * .5f; // half way to the first province: the walked part shows filled
									const auto saved_selection = view.selected_armies;
									view.selected_armies = {int(a)};
									state.map_state.pos = cat.army_positions[army.location];
									const auto arrow_popups = std::exchange(cat.message_popups, {});
									view.frontend.invalidate();
									view.draw();
									require(view.move_arrows.program != 0, "The movement arrows did not load");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-move-arrow.bmp"));
									army = saved_army;
									view.selected_armies = saved_selection;
									cat.message_popups = arrow_popups;
									break;
								}
								view.instant_arrows = false;
								if(arrow_armies) parked_armies = std::exchange(cat.armies, {});
								require(std::filesystem::exists(capture.parent_path() / (capture.stem().wstring() + L"-move-arrow.bmp")), "No French army showed a movement arrow");
								// Clicking an alert opens its screen (FUN_140e01070): decisions, court, estates.
								{
									const auto saved_page = view.frontend.visible_management();
									view.activate_ui({preview_ui_action::alert, 13});
									require(view.frontend.visible_management() == preview_management_page::decisions, "The decisions alert did not open the decisions view");
									view.activate_ui({preview_ui_action::alert, 4});
									require(view.frontend.visible_management() == preview_management_page::court, "The advisor alert did not open the court view");
									view.activate_ui({preview_ui_action::alert, 0x6d});
									require(view.frontend.visible_management() == preview_management_page::estates, "The estate alert did not open the estates view");
									view.frontend.open_management(saved_page);
								}
								// Great powers: a great power's province in its colour, one of a country outside them grey.
								view.select_map_mode(preview_map_mode::great_powers);
								view.draw();
								{
									auto const& gp_palette = cat.palettes[unsigned(preview_map_mode::great_powers) - 2];
									bool seen_gp = false, seen_other = false;
									for(size_t q = 1; q < cat.owners.size() && q < cat.province_profiles.size(); ++q) {
										if(cat.province_profiles[q].kind != preview_province_kind::land || !cat.owners[q] || cat.countries[cat.owners[q]].overlord) continue;
										const bool gp = std::ranges::find(cat.great_powers, cat.owners[q]) != cat.great_powers.end();
										const uint32_t want = gp ? (cat.countries[cat.owners[q]].color | 0xff000000u) : view.eu4_float_color(0.5f, 0.5f, 0.5f);
										require(gp_palette[q] == want, "The great powers map mode's colours are wrong");
										(gp ? seen_gp : seen_other) = true;
									}
									require(seen_gp && seen_other, "The great powers map mode found no great power");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-greatpowers.bmp"));
								}
								// Government: France (a monarchy) in common/governments' monarchy colour (179 25 25 in vanilla).
								view.select_map_mode(preview_map_mode::government);
								view.draw();
								{
									const auto monarchy = cat.government_colors.find(cat.countries[france].government_key);
									require(cat.government_colors.size() >= 5 && monarchy != cat.government_colors.end() && cat.palettes[unsigned(preview_map_mode::government) - 2][paris] ==
										view.eu4_float_color(monarchy->second[0] / 255.f, monarchy->second[1] / 255.f, monarchy->second[2] / 255.f), "The government map mode's colours are wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-mapmode-government.bmp"));
								}
								view.select_map_mode(preview_map_mode::political);
								cat.province_devastation[*rouen] = saved_devastation;
								// The great powers window: the top bar's great_power_button opens it; its rows are the eight great powers,
								// in the order England1444_11_13.eu4 lists them for Europe and beyond, France's row ranked 4th; Escape and
								// the Close button close it.
								if(catalog.interface_layouts.at("mercator_campaign").find(0, "great_powers")) {
									const auto opener = view.frontend.point({preview_ui_action::great_powers_open});
									require(opener.has_value(), "The top bar has no great powers button");
									click(*opener);
									view.draw();
									require(view.frontend.great_powers_open, "The great powers button did not open the window");
									const auto listed = view.frontend.great_power_rows(cat);
									static constexpr std::array<char const*, 8> reference{"MNG", "ENG", "TUR", "FRA", "MAM", "CAS", "TIM", "ARA"};
									std::string order;
									for(const auto id : listed) order += cat.countries[id].tag + " ";
									if(listed.size() != 8 || !std::ranges::equal(listed, reference, [&](unsigned id, char const* tag) { return cat.countries[id].tag == tag; }))
										throw std::runtime_error("The great powers differ from the 1444 save's (MNG ENG TUR FRA MAM CAS TIM ARA): " + order);
									require(listed[3] == unsigned(france) && preview_loc_or(cat, "ST", L"") == L"st" && preview_loc_or(cat, "TH", L"") == L"th",
										"France's great powers row is wrong");
									view.capture(capture.parent_path() / (capture.stem().wstring() + L"-great-powers.bmp"));
									SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
									view.draw();
									require(!view.frontend.great_powers_open, "Escape did not close the great powers window");
									click(*opener);
									view.draw();
									const auto closer = view.frontend.point({preview_ui_action::great_powers_close});
									require(view.frontend.great_powers_open && closer.has_value(), "The great powers window has no Close button");
									click(*closer);
									view.draw();
									require(!view.frontend.great_powers_open, "The Close button did not close the great powers window");
								}
								cat.state_prosperity.erase(key);
								if(!had_state) cat.states.erase(key);
								view.selected = before;
								view.frontend.show_province();
								view.frontend.invalidate();
								view.draw();
							}
							popups.erase(popups.begin() + 1, popups.end());
						}
						SendMessageW(view.hwnd, WM_KEYDOWN, VK_RETURN, 0);
						view.draw();
						require(popups.empty() && !view.frontend.message_popup_shown, "Enter did not close the message popup");
						// A message with a province offers "Go to" (DeclineButton, _BTN3): it closes the popup and centres the map there.
						// (Only where the layout has the popup: the external-UI fixture's layout does not.)
						if(catalog.interface_layouts.at("mercator_campaign").find(0, "message_popup")) {
							preview_log_message(view.data.catalog, unsigned(france), "REVOLT", L"", uint16_t(other.capital), {{L"$PROV$", L"London"}});
							view.frontend.invalidate();
							view.draw();
							const auto go_to = view.frontend.point({preview_ui_action::message_popup_goto});
							require(go_to.has_value() && view.frontend.point({preview_ui_action::message_popup_ok}).has_value(),
								"A popup with a province did not offer Go to and OK");
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-message-popup-goto.bmp"));
							state.map_state.pos = {0.1f, 0.1f};
							click(*go_to);
							const auto centre = catalog.province_centroids[other.capital] / glm::vec2{float(state.map_state.map_data.size_x), float(state.map_state.map_data.size_y)};
							require(popups.empty() && glm::length(state.map_state.pos - centre) < 1e-4f, "Go to did not close the popup and centre the map");
							popups.clear();
						}
						popups = saved_popups;
						log = saved;
					}
					view.draw();
				}
				// The treasury tooltip (the 02_tooltip_treasury reference): hover the top bar's gold icon.
				if(const auto& top_ui = catalog.interface_layouts.at("mercator_campaign"); view.width == 3440)
					if(const auto gold = top_ui.find(0, "treasury_icon"))
						if(const auto spot = view.frontend.point({preview_ui_action::tooltip, gold})) {
							SendMessageW(view.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(spot->x, spot->y));
							Sleep(600);
							view.draw();
							require(view.frontend.showing_tooltip(), "Hovering the treasury did not raise its tooltip");
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-treasury-tooltip.bmp"));
							SendMessageW(view.hwnd, WM_MOUSELEAVE, 0, 0);
							view.draw();
						}
				if(view.frontend.uses_docked_layout()) {
					const auto province_action = view.frontend.point({preview_ui_action::inspect_owner});
					require(province_action && province_action->x < view.width / 3 && province_action->y > view.height / 3,
						"The province inspection control is outside the floating lower-left window");
				}
				// The province window: native art fits the viewport, consumes clicks, explains icons, and closes.
				require(view.frontend.province_open(), "Selecting a foreign province did not open the province window");
				if(const auto& campaign_ui = catalog.interface_layouts.at("mercator_campaign"); campaign_ui.find(0, "province_window")) {
					const auto window = campaign_ui.find(0, "province_window");
					const auto close = view.frontend.point({preview_ui_action::close});
					require(close.has_value() && close->x < view.width / 2 && close->y > 0,
						"The province window has no reachable close control");
					const auto religion = campaign_ui.find(window, "religion_icon");
					const auto london_religion = catalog.province_profiles.at(other.capital).religion_icon;
					if(religion && london_religion && view.frontend.sprite_frames(campaign_ui.widgets[religion].sprite) >= london_religion) {
						const auto icon = view.frontend.point({preview_ui_action::tooltip, religion});
						require(icon.has_value(), "The religion icon is not a tooltip target");
						const auto before_click = view.selected;
						click(*icon);
						require(view.selected == before_click && view.frontend.province_open(),
							"Clicking inside the province window reached the map");
						SendMessageW(view.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(icon->x, icon->y));
						Sleep(600);
						view.draw();
						require(view.frontend.showing_tooltip(), "Hovering a province icon did not raise its tooltip");
						if(view.width == 3440) view.capture(capture.parent_path() / (capture.stem().wstring() + L"-province-tooltip.bmp"));
						SendMessageW(view.hwnd, WM_MOUSELEAVE, 0, 0);
					}
					// The buildings pane's close button collapses it; the edge tab restores it.
					if(const auto pane = campaign_ui.find(window, "buildings_pane")) {
						if(const auto hide = view.frontend.point({preview_ui_action::toggle, pane})) {
							click(*hide);
							view.draw();
							const auto show = view.frontend.point({preview_ui_action::toggle, pane});
							require(view.frontend.widget_collapsed(pane) && view.frontend.province_open() && show.has_value() &&
								view.selected == other.capital, "The buildings pane close button did not collapse only the pane");
							click(*show);
							view.draw();
							require(!view.frontend.widget_collapsed(pane) && view.selected == other.capital,
								"The buildings tab did not restore the pane");
						}
					}
					click(*close);
					require(!view.frontend.province_open() && view.selected == 0 && view.frontend.playing_country() == france,
						"The close control did not dismiss the province window");
					click(london);
					require(view.frontend.province_open() && view.selected == other.capital, "Reselecting London did not reopen the window");
					view.draw();
					// Representative provinces, chosen from data: the player's own capital, other historic
					// capitals, an inland province without fort or centre of trade, and one with several cores.
					if(view.width == 3440) {
						const auto& profiles = catalog.province_profiles;
						const auto find_original = [&](uint16_t original) -> uint16_t {
							for(size_t i = 1; i < profiles.size(); ++i) if(profiles[i].original_id == original) return uint16_t(i);
							return 0;
						};
						std::vector<std::pair<std::wstring, uint16_t>> samples{
							{L"paris", find_original(183)}, {L"constantinople", find_original(151)},
							{L"rome", find_original(118)}, {L"venice", find_original(112)}};
						// An uncolonised coastal province: the province view's Colonize button (preview_send_colonist).
						for(size_t i = 1; i < profiles.size() && i < catalog.impassable.size(); ++i)
							if(profiles[i].kind == preview_province_kind::land && !catalog.owners[i] && !catalog.impassable[i] && profiles[i].coastal) {
								samples.emplace_back(L"uncolonised", uint16_t(i));
								break;
							}
						for(size_t i = 1; i < profiles.size(); ++i) {
							auto const& p = profiles[i];
							if(p.kind != preview_province_kind::land || !catalog.owners[i]) continue;
							if(!p.coastal && p.fort_level == 0 && !p.center_of_trade && catalog.owners[i] == france &&
									std::ranges::none_of(samples, [](auto const& s) { return s.first == L"inland"; }))
								samples.emplace_back(L"inland", uint16_t(i));
							if(p.core_countries.size() >= 2 &&
									std::ranges::none_of(samples, [](auto const& s) { return s.first == L"cores"; }))
								samples.emplace_back(L"cores", uint16_t(i));
						}
						for(auto const& [label, id] : samples) {
							if(!id) continue;
							view.selected = id;
							state.map_state.set_selected_province(province::from_map_id(id));
							view.frontend.show_province();
							view.update_label();
							view.draw();
							require(view.frontend.province_open(), "Selecting a sample province did not open the window");
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-province-" + label + L".bmp"));
						}
						// The colonisation panel with natives, then with a French colony settling there (colonist_window and
						// present_envoy_window); the colony is removed again after the capture.
						for(size_t i = 1; i < profiles.size() && i < catalog.impassable.size(); ++i) {
							if(profiles[i].kind != preview_province_kind::land || catalog.owners[i] || catalog.impassable[i] || profiles[i].native_size <= 0)
								continue;
							const auto natives = uint16_t(i);
							view.selected = natives;
							state.map_state.set_selected_province(province::from_map_id(natives));
							view.frontend.show_province();
							view.update_label();
							view.draw();
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-province-natives.bmp"));
							view.data.catalog.colonies.push_back({natives, france, 0, 400000});
							view.frontend.invalidate();
							view.draw();
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-province-colony.bmp"));
							view.data.catalog.colonies.pop_back();
							view.frontend.invalidate();
							break;
						}
						// NewColonialCountryPopup: a French colonial nation in Canada for a moment (the first dormant slot, named
						// from colonial_canada's names), then the slot and the queue as they were.
						if(auto& cat = view.data.catalog; !cat.colonial_nation_slots.empty()) {
							const auto slot = cat.colonial_nation_slots.front();
							const auto saved = cat.countries[slot];
							auto& k = cat.countries[slot];
							k.overlord = france;
							k.subject_type = cat.subject_types.contains("crown_colony") ? "crown_colony" : "colony";
							k.colonial_nation_region = "colonial_canada";
							if(const auto name = preview_colonial_nation_name(cat, france, "colonial_canada"); !name.empty()) k.name = k.label = name;
							cat.new_colonial_popups.push_back(slot);
							view.frontend.invalidate();
							view.draw();
							require(view.frontend.colonial_popup_open() && view.frontend.colonial_name_edit == k.name,
								"The new colonial nation popup did not open with the suggested name");
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-colonial-nation-popup.bmp"));
							cat.new_colonial_popups.pop_back();
							cat.countries[slot] = saved;
							view.frontend.invalidate();
							view.draw();
						}
						require(profiles[find_original(183)].fort_level >= 1 && catalog.owners[find_original(183)] == france,
							"Paris should be a French-owned fortified capital at the 1444 start");
						require(profiles[other.capital].fort_level == 3 && profiles[other.capital].fort_buildings == 2 &&
							profiles[other.capital].fort_capital == 1 && profiles[other.capital].garrison == 3000,
							"London's fort level must derive from its castle (2) and capital status (1)");
						// London as its owner sees it, to compare with the installed game played as England.
						view.frontend.enter_campaign(england);
						view.selected = other.capital;
						state.map_state.set_selected_province(province::from_map_id(other.capital));
						view.frontend.show_province();
						view.update_label();
						view.draw();
						require(view.frontend.province_open() && view.frontend.playing_country() == england,
							"The owner's province view did not open");
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-province-london-owned.bmp"));
						view.frontend.enter_campaign(france);
						view.selected = other.capital;
						state.map_state.set_selected_province(province::from_map_id(other.capital));
						view.frontend.show_province();
						view.update_label();
						view.draw();
					}
				}
				const auto& london_profile = catalog.province_profiles.at(other.capital);
				require(london_profile.original_id == 236 && london_profile.kind == preview_province_kind::land &&
					london_profile.development == std::array{7, 7, 6}, "London province history did not retain original ID and components");
				const auto label_view = [&](uint32_t id) -> std::wstring const& { return catalog.province_labels.at(id); };
				require(label_view(london_profile.terrain) == L"Farmlands" && label_view(london_profile.region) == L"Britain" &&
					label_view(london_profile.culture) == L"English" && label_view(london_profile.religion) == L"Catholic" &&
					label_view(london_profile.goods) == L"Cloth" && label_view(london_profile.cores).find(other.name) != std::wstring::npos,
					"London geography, localization or cores did not reach the province inspector");
			require(label_view(london_profile.capital_name) == L"London" && label_view(london_profile.trade_node) == L"English Channel" &&
				london_profile.center_of_trade == 2 && london_profile.parliament && london_profile.coastal &&
				std::ranges::find(london_profile.buildings, "fort_15th") != london_profile.buildings.end() &&
				!london_profile.building_names.empty() && label_view(london_profile.building_names.front()) == L"Castle",
				"London's dated history (capital, trade node, centre of trade, parliament, buildings) did not reach the province window");
				const auto owner_button = view.frontend.point({preview_ui_action::inspect_owner});
				require(owner_button.has_value(), "The external province owner action is missing");
				click(*owner_button);
				require(view.frontend.inspection_subject() == england && view.frontend.playing_country() == france &&
					view.country == france && view.selected == other.capital, "Inspecting a province owner changed the player or selection");
				view.draw();
				if(view.width == 3440 || view.width == 1100) {
					const auto owner_capture = capture.parent_path() / (capture.stem().wstring() + L"-owner.bmp");
					view.capture(owner_capture);
				}
				click(london);
				require(view.frontend.inspection_subject() == france, "Selecting the province did not leave the owner inspector");
				view.draw();
				auto const& historical_management = catalog.management.at(france);
				const auto orleans = nation_id("ORL");
				require(historical_management.government.find(L"Charles VII") != std::wstring::npos &&
					historical_management.government.find(L"Louis") != std::wstring::npos,
					"Government binding did not retain the starting ruler and heir");
				require(std::ranges::any_of(historical_management.relations, [&](auto const& line) {
					return line == L"Subject · " + catalog.countries[orleans].name;
				}), "Diplomacy binding lost the historical Orleans dependency");
				require(std::accumulate(historical_management.development.begin(), historical_management.development.end(), int64_t(0))
					== historical.total_development, "Economy development totals do not match the copied province history");
				require(std::ranges::any_of(historical_management.leaders, [](auto const& line) {
					return line.find(L"Jean de Dunois") != std::wstring::npos;
				}), "Military binding lost the dated Dunois leader record");
				// Technology and ideas pages: start levels, names and national ideas from the installed definitions.
				auto const& french = catalog.countries[france];
				require(french.technology_level == 3 && catalog.technologies[0].size() > 4 && !catalog.technologies[0][3].name.empty() &&
					catalog.technologies[0][3].name.find(L"tech") == std::wstring::npos && catalog.technologies[0][4].year > 1440,
					"Technology levels lost their localised names or years");
				require(french.ideas.size() == 7 && !french.traditions.empty() && !french.ambition.empty() &&
					std::ranges::all_of(french.ideas, [](auto const& idea) { return !idea.name.empty() && !idea.effect.empty() &&
						idea.picture.starts_with(L"gfx/interface/ideas_EU4/"); }),
					"French national ideas were not read from common/ideas");
				require(french.religion_known && french.tolerance[0] == 4 && french.tolerance[1] == -2 && french.tolerance[2] == -3 &&
					std::abs(french.missionary_strength - 0.02) < 1e-9 && !french.religion_group.empty(),
					"French tolerance or missionary strength not derived from base_values and the Catholic modifiers");
				// France's starting tree: the Domination series (installed DLC) fill all five slots (slot 4 starts below row 1).
				std::array<bool, 5> mission_slots{};
				for(auto const& mission : french.missions) if(mission.slot >= 1 && mission.slot <= 5) mission_slots[mission.slot - 1] = true;
				require(french.mission_rows >= 5 && std::ranges::all_of(mission_slots, std::identity{}) &&
					std::ranges::all_of(french.missions, [](auto const& m) { return !m.name.empty() && !m.icon.empty() &&
						m.name.find(L"title") == std::wstring::npos; }),
					"French mission tree not selected from the installed mission series");
				require(std::ranges::any_of(french.mission_arrows, [](auto const& tier) {
					return std::ranges::any_of(tier, [](uint16_t cell) { return cell & mission_arrow_top; });
				}), "French mission prerequisites produced no arrows");
				require(french.ruler_dynasty == L"de Valois" && french.ruler_age == 41 && french.heir_age == 21,
					"French court ages or dynasty not derived from the dated ruler and heir");
				require(std::ranges::any_of(french.subjects, [&](auto const& subject) {
					return subject.first == orleans && subject.second == L"Appanage";
				}), "French subjects lost the Orleans appanage from history/diplomacy");
				// feudal_france_reform needs Domination: without it the start drops it (the 1445.2.2 save, Domination off, has
				// France's level empty), so the history reform shows only with the DLC.
				const bool domination = std::ranges::find(data.catalog.active_dlcs, "Domination") != data.catalog.active_dlcs.end();
				require((domination ? (!french.reforms.empty() && french.reforms[0].name == L"French Feudalism" &&
						french.reforms[0].icon == L"government_reform_feudal_france_reform")
						: std::ranges::none_of(french.reforms, [](auto const& r) { return r.name == L"French Feudalism"; })) &&
					french.accepted_cultures.size() >= 3 &&
					french.accepted_cultures[0].development > 0, "French reforms or accepted cultures not read from the country history");
				// The burghers show their custom_name estate_bourgeoisie (trigger culture_group = french), as EU4 names them.
				require(std::ranges::count_if(french.estates, [](auto const& estate) {
					return estate.first == L"Nobility" || estate.first == L"Clergy" || estate.first == L"Bourgeoisie";
				}) == 3, "French estates not decided from the estate triggers and starting reforms");
				require(french.merchants == 2 && std::abs(french.trade_efficiency_bonus) < 1e-9,
					"French merchants or trade efficiency not derived from base_values");
				// Court first: the top bar's flag opens the country window there, as EU4 does, and the other tabs are in that window.
				constexpr std::array management_pages{preview_management_page::court, preview_management_page::government,
					preview_management_page::diplomacy, preview_management_page::economy, preview_management_page::military,
					preview_management_page::technology, preview_management_page::ideas, preview_management_page::religion,
					preview_management_page::missions, preview_management_page::subjects,
					preview_management_page::trade, preview_management_page::stability, preview_management_page::decisions,
					preview_management_page::estates};
				// The country window is captured with the start armies back (EU4's captures have them: the military view's regiment
				// counts, the diplomacy view's men and ships); they are parked again for the province clicks after.
				const bool armies_back = !parked_armies.empty();
				if(armies_back) data.catalog.armies = std::move(parked_armies);
				for(const auto page : management_pages) {
					const auto tab = view.frontend.point({preview_ui_action::management, unsigned(page)});
					// A replacement layout (MERCATOR_UI_LAYOUT) may author only the four record pages.
					const bool optional_page = page == preview_management_page::technology || page == preview_management_page::ideas ||
						page == preview_management_page::religion || page == preview_management_page::missions ||
						page == preview_management_page::court || page == preview_management_page::subjects ||
						page == preview_management_page::trade || page == preview_management_page::stability ||
						page == preview_management_page::decisions || page == preview_management_page::estates;
					if(!tab && optional_page && std::getenv("MERCATOR_UI_LAYOUT")) continue;
					if(!tab) throw std::runtime_error("External management tab is missing: " +
						simple_fs::native_to_utf8(std::wstring(management_page_labels[unsigned(page)])));
					click(*tab);
					require(view.frontend.visible_management() == page && view.selected == other.capital && view.country == france &&
						!view.clock.running, "A management tab changed the map selection, player country, or calendar state");
					view.draw();
					if(view.width == 3440 || view.width == 1100) {
						const auto detail_capture = capture.parent_path() / (capture.stem().wstring() + L"-" +
							management_page_labels[unsigned(page)] + L".bmp");
						view.capture(detail_capture);
					}
					// A node row's Send opens send_merchant_window; Collect sends a free merchant, Recall frees it, Cancel closes.
					if(page == preview_management_page::trade && !std::getenv("MERCATOR_UI_LAYOUT")) {
						auto const& nation = data.catalog.countries[france];
						const auto home = data.catalog.province_profiles[nation.capital].trade_node_index;
						uint16_t node = 0;
						for(uint16_t n = 1; n < data.catalog.trade_outgoing.size() && !node; ++n)
							if(n != home && view.frontend.point({preview_ui_action::merchant, n}) &&
									std::ranges::none_of(nation.merchants_placed, [&](auto const& m) { return m.node == n; }) &&
									preview_merchant_command_refusal(data.catalog, france, n, false) == preview_merchant_refusal::none) node = n;
						require(node != 0, "No trade row offers a node France can send a merchant to");
						click(*view.frontend.point({preview_ui_action::merchant, node}));
						view.draw();
						require(view.frontend.merchant_node == node && view.frontend.point({preview_ui_action::merchant_cancel}).has_value(),
							"Send did not open the merchant window");
						if(view.width == 3440 || view.width == 1100)
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-Trade-merchant.bmp"));
						const auto placed_before = nation.merchants_placed.size();
						const auto collect = view.frontend.point({preview_ui_action::merchant_collect});
						require(collect.has_value(), "The merchant window's Collect from Trade is missing or disabled");
						click(*collect);
						view.draw();
						require(nation.merchants_placed.size() == placed_before + 1 && nation.merchants_placed.back().node == node &&
							!view.frontend.merchant_node, "Collect did not send the merchant and close the window");
						click(*view.frontend.point({preview_ui_action::merchant, node}));
						view.draw();
						const auto recall = view.frontend.point({preview_ui_action::merchant_recall});
						require(recall.has_value(), "Recall is missing for a node with our merchant");
						click(*recall);
						view.draw();
						require(nation.merchants_placed.size() == placed_before && !view.frontend.merchant_node, "Recall did not free the merchant");
					}
					if(page == preview_management_page::diplomacy) {
						// The sub-tabs: feedback, then back to opinions (actions is inactive for the player's own country).
						for(unsigned sub : {2u, 1u}) {
							const auto sub_tab = view.frontend.point({preview_ui_action::diplomacy_tab, sub});
							if(!sub_tab && std::getenv("MERCATOR_UI_LAYOUT")) break; // a mod layout without the sub-tabs
							const auto missing = "Diplomacy sub-tab " + std::to_string(sub) + " has no button (window " + std::to_string(view.width) + "x" + std::to_string(view.height) + ")";
							require(sub_tab.has_value(), missing.c_str());
							click(*sub_tab);
							view.draw();
							require(view.frontend.diplomacy_subtab() == sub, "A diplomacy sub-tab did not open");
							if(sub != 1 && (view.width == 3440 || view.width == 1100))
								view.capture(capture.parent_path() / (capture.stem().wstring() + L"-Diplomacy-feedback.bmp"));
						}
						// The relations list follows EU4's rows; it scrolls when a country's rows overflow it, and the
						// wheel over it never reaches the map.
						auto history_point = view.frontend.scrollable_history_point();
						if(!history_point) history_point = view.frontend.widget_point("diplomacy_relations");
						require(history_point.has_value(), "The diplomacy relations list is missing");
						const bool overflows = view.frontend.scrollable_history_point().has_value();
						ClientToScreen(view.hwnd, &*history_point);
						const auto camera_zoom = state.map_state.zoom;
						SendMessageW(view.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), MAKELPARAM(history_point->x, history_point->y));
						view.ease_zoom(1.f);
						require((!overflows || view.frontend.history_scroll_offset() > 0) && camera_zoom == state.map_state.zoom,
							"Wheel input over the diplomacy list reached the map or did not scroll it");
					}
				}
				if(armies_back) parked_armies = std::exchange(data.catalog.armies, {});
				// The ledger starts closed; its minimap-bar button opens it and its close button hides it again.
				if(const auto ledger = catalog.interface_layouts.at("mercator_campaign").find(0, "ledger")) {
					require(view.frontend.widget_collapsed(ledger), "The ledger should start closed");
					const auto open_ledger = view.frontend.point({preview_ui_action::toggle, ledger});
					require(open_ledger.has_value(), "The ledger button is missing");
					click(*open_ledger);
					view.draw();
					require(!view.frontend.widget_collapsed(ledger) && view.frontend.playing_country() == france,
						"The ledger button did not open the ledger");
					if(view.width == 3440 || view.width == 1100)
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-Ledger.bmp"));
					const auto close_ledger = view.frontend.point({preview_ui_action::toggle, ledger});
					require(close_ledger.has_value(), "The ledger close button is missing");
					click(*close_ledger);
					view.draw();
					require(view.frontend.widget_collapsed(ledger), "The ledger did not close");
				}
				// The in-game menu opens from the minimap bar and offers exit to menu and exit game; Close hides it.
				if(const auto menu = catalog.interface_layouts.at("mercator_campaign").find(0, "ingame_menu")) {
					require(view.frontend.widget_collapsed(menu), "The in-game menu should start closed");
					const auto open_menu = view.frontend.point({preview_ui_action::toggle, menu});
					require(open_menu.has_value(), "The menu button is missing");
					click(*open_menu);
					view.draw();
					require(!view.frontend.widget_collapsed(menu) && view.frontend.point({preview_ui_action::quit}).has_value() &&
						view.frontend.point({preview_ui_action::back}).has_value(), "The in-game menu lacks its exit controls");
					if(view.width == 3440 || view.width == 1100)
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-Menu.bmp"));
					// Options opens the settings window; its Shadows checkbox flips the graphics setting and back.
					if(const auto settings = catalog.interface_layouts.at("mercator_campaign").find(0, "ingame_settings")) {
						const auto open_settings = view.frontend.point({preview_ui_action::toggle, settings});
						require(open_settings.has_value(), "The in-game menu has no Options button");
						click(*open_settings);
						view.draw();
						const auto before = view.graphics.shadows;
						const auto checkbox = view.frontend.point({preview_ui_action::toggle_shadows});
						require(!view.frontend.widget_collapsed(settings) && checkbox.has_value(), "The settings window lacks its Shadows checkbox");
						if(view.width == 3440 || view.width == 1100)
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-Settings.bmp"));
						click(*checkbox);
						view.draw();
						require(view.graphics.shadows != before && view.frontend.shadows_on == view.graphics.shadows, "The Shadows checkbox did not change the setting");
						click(*view.frontend.point({preview_ui_action::toggle_shadows}));
						click(*view.frontend.point({preview_ui_action::toggle, settings}));
						view.draw();
						require(view.graphics.shadows == before && view.frontend.widget_collapsed(settings), "The settings window did not restore and close");
					}
					click(*view.frontend.point({preview_ui_action::toggle, menu}));
					view.draw();
					require(view.frontend.widget_collapsed(menu) && view.frontend.playing_country() == france, "The in-game menu did not close");
				}
				// The start's truces from history wars (Varna's: the Ottomans with Hungary, Karaman's leaving 1444.8.1), as in
				// England1444_11_13; none between two of Varna's attackers.
				{
					const auto truce_between = [&](char const* a, char const* b) {
						const auto x = catalog.tag_index.find(a), y = catalog.tag_index.find(b);
						return x != catalog.tag_index.end() && y != catalog.tag_index.end() && std::ranges::any_of(catalog.truces, [&](auto const& t) {
							return ((t.first == x->second && t.second == y->second) || (t.first == y->second && t.second == x->second)) && t.until > catalog.today; });
					};
					require(truce_between("TUR", "HUN") && truce_between("TUR", "KAR") && truce_between("MLO", "VEN") && !truce_between("HUN", "SER"),
						"The start's history-war truces are wrong");
				}
				// The war icons beside the minimap: a war with England shows England's shield, the war score and an enthusiasm icon.
				{
					preview_catalog::war probe;
					probe.attackers = {unsigned(france)};
					probe.defenders = {unsigned(england)};
					probe.name = L"Test war";
					data.catalog.wars.push_back(probe);
					view.frontend.invalidate();
					view.draw();
					auto const& icons = view.frontend.war_icon_rows;
					require(icons.size() == 1 && icons[0].enemy == unsigned(england) && icons[0].enthusiasm.starts_with("GFX_war_enthusiasm_"),
						"The war icon for a war with England is missing");
					if(view.width == 2560) view.capture(capture.parent_path() / (capture.stem().wstring() + L"-war-icons.bmp"));
					// Its click opens the war overview: France's side and England's, the war's name; Escape closes it.
					view.activate_ui({preview_ui_action::war_icon, unsigned(england)});
					view.draw();
					require(view.frontend.war_overview_enemy == unsigned(england) && view.frontend.war_overview_rows[0].size() == 1 &&
						view.frontend.war_overview_rows[0][0].country == unsigned(france) && view.frontend.war_overview_rows[1].size() == 1 &&
						view.frontend.war_overview_rows[1][0].leader, "The war icon did not open the war overview");
					if(view.width == 2560) view.capture(capture.parent_path() / (capture.stem().wstring() + L"-war-overview.bmp"));
					SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
					require(view.frontend.war_overview_enemy == 0, "Escape did not close the war overview");
					data.catalog.wars.pop_back();
					view.frontend.invalidate();
					view.draw();
					// The declare war dialog on England: its casus belli list (No Casus Belli picked when none is held), England's
					// side, and Escape closing it without a war.
					const auto wars_before = data.catalog.wars.size();
					view.frontend.open_diplomacy(unsigned(england));
					view.frontend.open_declare_war(unsigned(england));
					view.draw();
					require(view.frontend.declare_war_target == unsigned(england) &&
						(view.frontend.declare_war_cbs.empty() ? view.frontend.declare_war_cb.empty() : view.frontend.declare_war_cb == view.frontend.declare_war_cbs.front()),
						"The declare war dialog did not open on England");
					if(view.width == 2560) view.capture(capture.parent_path() / (capture.stem().wstring() + L"-declare-war.bmp"));
					view.activate_ui({preview_ui_action::declare_war_cb, 0});
					require(view.frontend.declare_war_cb.empty(), "No Casus Belli was not picked");
					SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
					require(view.frontend.declare_war_target == 0 && data.catalog.wars.size() == wars_before, "Escape did not close the declare war dialog");
				}
				// Right-clicking a foreign country's land opens its diplomacy view, as in EU4; the capture shows it.
				{
					auto const& english = catalog.countries[england];
					state.map_state.pos = english.position;
					view.draw();
					const auto london_point = view.screen(english.position.x, english.position.y);
					POINT on_screen{london_point.x, london_point.y};
					ClientToScreen(view.hwnd, &on_screen);
					SendMessageW(view.hwnd, WM_CONTEXTMENU, WPARAM(view.hwnd), MAKELPARAM(on_screen.x, on_screen.y));
					view.draw();
					require(view.frontend.visible_management() == preview_management_page::diplomacy &&
						view.frontend.diplomacy_country() == england && view.frontend.playing_country() == france,
						"Right-clicking England did not open its diplomacy view");
					// England's view is captured with the start armies too (its men and ships, 27k and 33 in EU4's capture).
					const bool england_armies = !parked_armies.empty();
					if(england_armies) data.catalog.armies = std::move(parked_armies);
					// Another country's view keeps the chosen sub-tab (opinions here); the actions tab opens its list.
					if(const auto actions_tab = view.frontend.point({preview_ui_action::diplomacy_tab, 0u})) {
						click(*actions_tab);
						view.draw();
						require(view.frontend.diplomacy_subtab() == 0, "The actions sub-tab did not open for another country");
					} else require(std::getenv("MERCATOR_UI_LAYOUT") != nullptr, "The diplomacy view has no actions sub-tab button");
					if(view.width == 3440 || view.width == 1100)
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-diplomacy-england-actions.bmp"));
					// A category opens to list its actions beneath it, and closes again.
					if(catalog.interface_layouts.at("mercator_campaign").find(0, "diplomacy_actions")) {
						const auto alliance = view.frontend.point({preview_ui_action::diplomacy_category, 1});
						require(alliance.has_value(), "The diplomacy view has no Alliance actions category");
						click(*alliance);
						view.draw();
						const auto landed = view.frontend.hit(alliance->x, alliance->y);
						const auto opened_message = "The Alliance actions category did not open (hit " + std::to_string(int(landed.action)) + "/" +
							std::to_string(landed.argument) + " at " + std::to_string(alliance->x) + "," + std::to_string(alliance->y) + ")";
						require(view.frontend.diplomacy_category_open(0) && view.frontend.visible_management() == preview_management_page::diplomacy,
							opened_message.c_str());
					}
					if(view.width == 3440 || view.width == 1100)
						view.capture(capture.parent_path() / (capture.stem().wstring() + L"-diplomacy-england.bmp"));
					if(const auto feedback = view.frontend.point({preview_ui_action::diplomacy_tab, 2u})) {
						click(*feedback);
						view.draw();
						if(view.width == 3440 || view.width == 1100)
							view.capture(capture.parent_path() / (capture.stem().wstring() + L"-diplomacy-england-feedback.bmp"));
					}
					if(england_armies) parked_armies = std::exchange(data.catalog.armies, {});
				}
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
				require(view.frontend.playing_country() == france && view.frontend.visible_management() == preview_management_page::inspector,
					"Escape from a management page did not return to the province inspector");
				if(view.frontend.province_open()) {
					SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
					require(!view.frontend.province_open() && view.frontend.playing_country() == france,
						"Escape did not close the province window before leaving the campaign");
				}
				// Escape with nothing open shows the in-game menu and keeps the country; the menu's Exit returns to the lobby.
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
				require(view.frontend.playing_country() == france, "Escape left the campaign");
				view.activate_ui({preview_ui_action::back});
				require(!view.frontend.playing_country() && !view.exit && !view.clock.running, "Campaign return did not restore the lobby");
				view.clock.set_speed(1);
				out << "layout=" << view.width << 'x' << view.height << " dpi=" << layout.dpi << " rail=" << view.frontend.width()
					<< " country=" << historical.tag << " provinces=" << historical.owned
					<< " development=" << historical.total_development << '\n';
			};
			if(size) verify_layout({*size, 96});
			else for(auto const& layout : layouts) verify_layout(layout);
			if(!parked_armies.empty()) data.catalog.armies = std::move(parked_armies);
			for(auto& e : parked_events) data.catalog.pending_events.push_back(std::move(e));
			PROCESS_MEMORY_COUNTERS memory{};
			K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
			out << "layouts=" << catalog.interface_layouts.size() << " sprite_definitions=" << catalog.interface_sprites.size()
				<< " source_diagnostics=" << catalog.interface_diagnostics.size() << '\n';
			for(auto const& missing : view.frontend.missing_campaign_sprites()) out << "missing_campaign_sprite=" << missing << '\n';
			for(auto const& diagnostic : catalog.interface_diagnostics) out << "ui_source_diagnostic=" << diagnostic << '\n';
			out << "ms_to_ready=" << std::chrono::duration<double, std::milli>(ready - began).count()
				<< "\nworking_set_bytes=" << memory.WorkingSetSize << "\npeak_working_set_bytes=" << memory.PeakWorkingSetSize
				<< "\npassed=installed_dds,installed_font,installed_flag,country_list,map_selection,scroll_isolation,click_isolation,calendar,five_speed_calendar,nested_layout,authored_clock,campaign_entry,foreign_province_inspection,localized_province_details,province_owner_inspection,campaign_return,campaign_minimap_pan,campaign_minimap_zoom,authored_map_modes,external_inspector,keyboard_focus,clockless_lobby_upper_right_campaign_clock,main_menu,edge_docked_navigation,government_history,diplomatic_history,economic_development,military_leaders,management_window_navigation,management_list_scroll,province_window_close,province_window_tooltip,province_window_input,framebuffer\n";
			return out ? 0 : 1;
		}
		if(parity) {
			if(GetEnvironmentVariableW(L"MERCATOR_SURFACE_PROBES", nullptr, 0) ||
					GetEnvironmentVariableW(L"MERCATOR_MAP_EDGE_STUDY", nullptr, 0) > 1 ||
					GetEnvironmentVariableW(L"MERCATOR_CONTOUR_STUDY", nullptr, 0) > 1 ||
					GetEnvironmentVariableW(L"MERCATOR_JUNCTION_STUDY", nullptr, 0) > 1 ||
					GetEnvironmentVariableW(L"MERCATOR_BORDER_MIPS_STUDY", nullptr, 0) > 1 ||
					GetEnvironmentVariableW(L"MERCATOR_COAST_LAYER_STUDY", nullptr, 0) > 1)
				view.prepare_surface_probes(read_pdx_asset(height_path), imported->snapshot.geography.river_indices, terrain_classes);
			capture_map_parity(view, *imported, output, world_ready - began, ready - began);
			return 0;
		}
		if(modded && verify) {
			trace("mod framebuffer checks");
			std::ofstream out(report);
			if(!out) throw std::runtime_error("Cannot open mod preview report");
			const auto& map = imported->snapshot.map;
			out << "map=" << map.width << 'x' << map.height << " rendered_provinces=" << data.colors.size() - 1
				<< " tags=" << imported->snapshot.countries.size() - 1
				<< " regions=" << imported->snapshot.geography.regions.size() - 1
				<< "\nheightmap=" << mercator::eu4::display_path(height_path)
				<< "\nterrain_atlas=" << mercator::eu4::display_path(data.catalog.asset(L"map/terrain/atlas0.dds"))
				<< "\ngeometry_edges=" << map.geometry.edges.size() / 2
				<< " alice_geometry_edges=" << state.world.province_adjacency_size()
				<< "\nterrain_tiles=" << bool(view.ground_textures[1]) << " relief=" << view.relief.available()
				<< " ground_objects=" << data.catalog.ground_objects.size()
				<< "\nms_to_ready=" << std::chrono::duration<double, std::milli>(ready - began).count()
				<< "\nsun_east=" << view.lighting.sun.x << " sun_up=" << view.lighting.sun.y << " sun_north=" << view.lighting.sun.z << '\n';
			unsigned checked = 0;
			for(unsigned i = 1; i < data.catalog.countries.size() && checked < 5; ++i) {
				const auto& nation = data.catalog.countries[i];
				if(!nation.capital || data.catalog.owners[nation.capital] != i) continue;
				state.map_state.pos = nation.position;
				state.map_state.zoom = 18.f;
				const auto at = view.screen(nation.position.x, nation.position.y);
				if(view.pick(at.x, at.y) != nation.capital) continue;
				view.draw();
				std::array<unsigned char, 4> color{};
				glReadPixels(at.x, view.dock() + view.height - 1 - at.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
				if(rgb(color[0], color[1], color[2]) != data.colors[nation.capital])
					throw std::runtime_error("Mod preview historical capital color mismatch");
				out << nation.tag << "_capital_id=" << imported->map_to_source[nation.capital] << '\n';
				++checked;
			}
			if(!checked) throw std::runtime_error("No valid capital sample in the mod snapshot");
			view.fit();
			view.perspective_view = !overhead;
			view.light_terrain = true;
			view.raised_terrain = true;
			view.animate_water = true;
			view.show_rivers = true;
			view.captions = view.captions_loaded;
			view.draw();
			view.capture(output);
			if(view.terrain_available()) {
				view.terrain = true;
				view.terrain_mix = 1.f;
				view.captions = false;
				auto terrain_output = output;
				terrain_output.replace_filename(output.stem().wstring() + L"-terrain.bmp");
				view.draw();
				view.capture(terrain_output);
				if(view.ground_textures[1]) {
					const auto& ids = imported->snapshot.geography.terrain_indices;
					const auto& provinces = state.map_state.map_data.province_id_map;
					const unsigned first_water = province::to_map_id(state.province_definitions.first_sea_province);
					int material = -1;
					size_t point = 0;
					for(unsigned y = 1; y + 1 < map.height; ++y) for(unsigned x = 1; x + 1 < map.width; ++x) {
						const size_t i = size_t(y) * map.width + x;
						const int id = ids[i];
						if(id <= material || id >= 16 || !provinces[i] || (first_water && provinces[i] >= first_water)) continue;
						const auto mask = terrain_classes.snow[0] | terrain_classes.water[0];
						if((mask & (1u << id)) || ids[i - 1] != id || ids[i + 1] != id ||
								ids[i - map.width] != id || ids[i + map.width] != id) continue;
						material = id;
						point = i;
					}
					if(material >= 0) {
						const glm::vec2 anchor{(float(point % map.width) + .5f) / map.width,
							(float(point / map.width) + .5f) / map.height};
						state.map_state.zoom = 25.f;
						view.pin_anchor(anchor, {view.width * .5f, view.height * .5f});
						std::array<uint8_t, 4 * 32 * 32> base{}, detailed{}, without_normals{};
						const auto read = [&](auto& sample) {
							view.draw();
							glReadPixels(view.width / 2 - 16, view.dock() + view.height / 2 - 16,
								32, 32, GL_RGBA, GL_UNSIGNED_BYTE, sample.data());
						};
						view.detail_terrain = false;
						read(base);
						view.detail_terrain = true;
						const auto terrain_normals = std::exchange(view.ground_textures[3], 0);
						read(without_normals);
						view.ground_textures[3] = terrain_normals;
						read(detailed);
						terrain_output.replace_filename(output.stem().wstring() + L"-terrain-detail.bmp");
						view.capture(terrain_output);
						out << "detail_atlas_index=" << material << " original_province=" << imported->map_to_source[provinces[point]]
							<< " mip_limit=" << view.terrain_max_mip << " diffuse_visible=" << (base != without_normals)
							<< " normal_visible=" << (without_normals != detailed) << '\n';
					}
				}
			}
			if(GetEnvironmentVariableW(L"MERCATOR_GROUND_CAPTURE", nullptr, 0)) {
				state.map_state.zoom = 45.f;
				view.captions = view.sites = false;
				const auto sample = [&](bool enabled) {
					view.show_ground_objects = enabled;
					view.draw();
					std::array<uint8_t, 96 * 96 * 4> pixels{};
					glReadPixels(view.width / 2 - 48, view.dock() + view.height / 2 - 48, 96, 96, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					return pixels;
				};
				const auto is_mod_mesh = [&](auto const& ground) {
					const auto relative = data.catalog.models.at(ground.model).path.lexically_relative(data.catalog.root);
					return relative.empty() || *relative.begin() == L"..";
				};
				const bool has_mod_mesh = std::ranges::any_of(data.catalog.ground_objects, is_mod_mesh);
				auto capture = output;
				bool verified = false;
				for(const auto& ground : data.catalog.ground_objects) {
					if(has_mod_mesh && !is_mod_mesh(ground)) continue;
					const auto& mesh = data.catalog.models.at(ground.model).path;
					view.pin_anchor(ground.position, {view.width * .5f, view.height * .5f});
					const auto plain = sample(false);
					const auto with_object = sample(true);
					if(!view.models.ready(ground.model) || plain == with_object ||
							view.pick(view.width / 2, view.height / 2) != imported->source_to_map.at(ground.original_id)) continue;
					capture.replace_filename(output.stem().wstring() + L"-ground-on.bmp");
					view.capture(capture);
					sample(false);
					capture.replace_filename(output.stem().wstring() + L"-ground-off.bmp");
					view.capture(capture);
					out << "ground_mesh=" << mercator::eu4::display_path(mesh) << " ground_province=" << ground.original_id
						<< " ground_visible=1\n";
					verified = true;
					break;
				}
				if(!verified) throw std::runtime_error("No resolved mod-preview landmark reached the framebuffer");
			}
			if(GetEnvironmentVariableW(L"MERCATOR_MOD_GRAPHICS_CAPTURE", nullptr, 0))
				capture_mod_graphics(view, *imported, output, out);
			if(GetEnvironmentVariableW(L"MERCATOR_STATIC_CAPTURE", nullptr, 0)) {
				parity_framebuffer target;
				if(const auto size = parity_capture_size()) target.resize(view, *size);
				const preview_frame_timer timer;
				capture_static_map_modes(view, output.parent_path() / (output.stem().wstring() + L"-modes"), timer);
				out << "static_modes=" << preview_map_mode_names.size() << '\n';
			}
			PROCESS_MEMORY_COUNTERS peak{};
			if(K32GetProcessMemoryInfo(GetCurrentProcess(), &peak, sizeof(peak)))
				out << "peak_working_set_bytes=" << peak.PeakWorkingSetSize << '\n';
			return out && glGetError() == GL_NO_ERROR ? 0 : 1;
		}
#endif
		if(verify) {
			unsigned label_cases = 0, curved_cases = 0;
#ifdef MERCATOR_EU4_PREVIEW
			verify_surface_probes(view, imported.get(), read_pdx_asset(height_path), terrain_classes);
#endif
			view.draw();
			if(!eu4) {
					verify_contour_crossings();
			verify_preview_dds_cube();
			verify_preview_label_paths();
			verify_preview_font_sampler();
			verify_preview_terrain_materials();
			verify_preview_lighting();
#ifdef MERCATOR_EU4_PREVIEW
			verify_preview_reference();
			{
				const auto weather = mercator::eu4::script::parse("arid={ 1 token=2 } mild_winter={ 1 } severe_winter={ 1 99 } normal_monsoon={ 1 2 } impassable={ 1 }");
				const auto primary = read_preview_climate_group(weather, 3, climate_groups);
				const auto winters = read_preview_climate_group(weather, 3, winter_groups);
				const auto monsoons = read_preview_climate_group(weather, 3, monsoon_groups);
				if(primary != std::vector<uint8_t>{0,2,0} || winters != std::vector<uint8_t>{0,3,0} ||
						monsoons != std::vector<uint8_t>{0,2,2})
					throw std::runtime_error("Synthetic climate groups lost an overlap or accepted malformed membership");
				preview_mode_colors authored;
				append_preview_colors(authored, mercator::eu4::script::parse(
					"group={ valid={ color={ 0 1 0 } } invalid={ color={ 0 -1 0 } } extra={ color={ 0 1 0 1 } } }"), 1.f, true);
				append_preview_colors(authored, mercator::eu4::script::parse(
					"valid={ color={ 2 12 0 } } black={ color={ 0 0 0 } }"), 255.f);
				if(authored.size() != 2 || mode_authored_color(authored, "valid") != rgb(2, 12, 0) ||
						mode_authored_color(authored, "black") != rgb(0, 0, 0) ||
						mode_authored_color(authored, "invalid") != mode_category("invalid"))
					throw std::runtime_error("Synthetic authored color validation or precedence failed");

				const auto objects = mercator::eu4::script::parse(R"(
					type = { type = building use_animation = no scale = .5f
					  object = { name = other hidden_on_start = no position = { 1 .25 3 } rotation = { 0 -90 0 } }
					  object = { hidden_on_start = yes position = { 1 0 3 } rotation = { 0 0 0 } }
					  object = { position = { 1 0 } rotation = { 0 0 0 } }
					  object = { position = { 1 0 3 } rotation = { 1 0 0 } }
					  object = { position = { 1 nan 3 } rotation = { 0 0 0 } }
					}
					type = { type = sky use_animation = yes object = { position = { 1 0 3 } rotation = { 0 0 0 } } }
					type = { type = frame use_animation = no always_visible = yes object = { position = { 1 0 3 } rotation = { 0 0 0 } } }
				)");
				const auto paths = mercator::eu4::script::parse(normalize_preview_graphics_paths(
					R"(file="gfx\models\\desert.mesh" label="quoted \"text\" # keep")"));
				if(paths.scalar(0, "file") != "gfx/models//desert.mesh" || paths.scalar(0, "label") != "quoted \"text\" # keep")
					throw std::runtime_error("Installed mesh path normalization failed");
				unsigned accepted = 0;
				for_preview_ground_objects(objects, [&](auto const& item) {
					if(item.entity != "building" || item.at != glm::vec3(1.f, .25f, 3.f) ||
							item.scale != .5f || std::abs(item.yaw + 1.5707963f) > .00001f)
						throw std::runtime_error("Ambient transform or named type failed");
					++accepted;
				});
				if(accepted != 1) throw std::runtime_error("Ambient placement exclusions failed");
			}
#endif
			{
				preview_seasons calendar;
				calendar.loaded = true;
				calendar.windows = {{
					{preview_day_of_year(12, 1), preview_day_of_year(2, 28)},
					{preview_day_of_year(4, 1), preview_day_of_year(5, 1)},
					{preview_day_of_year(6, 1), preview_day_of_year(9, 10)},
					{preview_day_of_year(10, 10), preview_day_of_year(10, 31)}}};
				const auto january = calendar.sample({1445, 1, 15});
				const auto july = calendar.sample({1445, 7, 15});
				const auto november = calendar.sample({1444, 11, 11});
				if(january.first != preview_season::winter || january.mix != 0.f || january.snow != 1.f ||
						july.first != preview_season::summer || july.mix != 0.f || july.snow != 0.f ||
						november.first != preview_season::autumn || november.second != preview_season::winter ||
						november.mix <= 0.f || november.mix >= 1.f || november.snow != 0.f ||
						preview_day_of_year(2, 29) != preview_day_of_year(2, 28) || preview_day_of_year(4, 31) != -1)
					throw std::runtime_error("Synthetic season interpolation failed");
				std::array<uint16_t, 32> ids{};
				for(unsigned row = 0; row < 4; ++row) {
					std::fill_n(ids.begin() + row * 8, 4, uint16_t(1));
					std::fill_n(ids.begin() + row * 8 + 4, 2, uint16_t(2));
				}
				constexpr std::array<uint8_t, 3> zones{0, 1, 3};
				// One 8 x 8 cell per fog texel (here the whole 8 x 4 map): 16 province-1 pixels (mild 90), 8 province-2
				// (severe 255) and 8 unzoned average to 109; 3 permanent-snow (index 16) pixels give 2 x 3.
				std::array<uint8_t, 32> terrain{};
				terrain[0] = terrain[9] = terrain[31] = 16;
				const auto field = build_preview_winter_field(8, 4, ids, zones, {0, 90, 145, 255}, terrain);
				if(field.width != 1 || field.height != 1 || field.pixels != std::vector<uint8_t>{109, 6})
					throw std::runtime_error("Synthetic winter field orientation or averaging failed");
			}
			{
				std::vector<preview_foliage> trees{{{.01f, .5f}, 0, 0.f, 1, 3, true}, {{.50f, .5f}, 0, 0.f, 2, 7, true},
					{{.99f, .5f}, 0, 0.f, 3, 4, true}};
				preview_foliage_tiles tiles;
				tiles.partition(trees);
				unsigned coast = 0, world = 0;
				const auto wrapped = tiles.visit(trees, {-.02f, .45f}, {.02f, .55f}, [&](auto const& tree) { coast += tree.province; });
				const auto full = tiles.visit(trees, {-.15f, 0.f}, {1.15f, 1.f}, [&](auto const&) { ++world; });
				if(wrapped != 2 || coast != 4 || full != 3 || world != 3 ||
						preview_foliage_lod_for(200.f) != 0 || preview_foliage_lod_for(60.f) != 2 || preview_foliage_lod_for(10.f) != 4)
					throw std::runtime_error("Vegetation spatial queries or projected mesh levels failed");
			}
			view.draw();
			for(unsigned i = 0; i < 6; ++i)
				view.check((float(i % 3) + .5f) / 3.f, (float(i / 3) + .5f) / 2.f, uint16_t(i + 1));
			view.capture(output);
			std::array<preview_visibility, 7> fog{};
			fog[1] = preview_visibility::unexplored;
			fog[2] = preview_visibility::unobserved;
			const auto sample_fog = [&](unsigned id) {
				const auto point = view.screen((float(id) - .5f) / 3.f, .25f);
				std::array<uint8_t, 4> pixel{};
				glReadPixels(point.x, view.dock() + view.height - 1 - point.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
				return glm::ivec3(pixel[0], pixel[1], pixel[2]);
			};
			const auto explored = sample_fog(1), observed = sample_fog(2), visible = sample_fog(3);
			const auto first_province = view.screen(.5f / 3.f, .25f);
			view.select(first_province.x, first_province.y);
			view.set_visibility(1, fog);
			view.draw();
			const auto unknown = sample_fog(1), unobserved = sample_fog(2);
			if(glm::any(glm::greaterThan(glm::abs(unknown - glm::ivec3(33, 38, 43)), glm::ivec3(1))) ||
					observed == unobserved || unobserved.g >= observed.g || sample_fog(3) != visible ||
					view.selected || view.pick(first_province.x, first_province.y) != 1)
				throw std::runtime_error("Synthetic per-province visibility compositing failed");
			view.select(first_province.x, first_province.y);
			if(view.selected) throw std::runtime_error("Unexplored province was selectable");
			std::array<preview_visibility, 7> discovered{};
			const auto fade = std::chrono::milliseconds(240);
			view.set_visibility(1, discovered, fade);
			view.draw();
			if(sample_fog(1) != unknown) throw std::runtime_error("Discovery fade did not start at the old state");
			view.advance_visuals(fade / 2);
			view.draw();
			const auto midpoint = sample_fog(1);
			if(midpoint == unknown || midpoint == explored) throw std::runtime_error("Discovery did not interpolate");
			view.set_visibility(1, discovered, fade);
			view.draw();
			if(sample_fog(1) != midpoint) throw std::runtime_error("Repeated visibility snapshot restarted its transition");
			discovered[1] = preview_visibility::unobserved;
			view.set_visibility(1, discovered, fade);
			view.draw();
			if(glm::any(glm::greaterThan(glm::abs(sample_fog(1) - midpoint), glm::ivec3(1))))
				throw std::runtime_error("A new visibility snapshot interrupted a transition discontinuously");
			view.advance_visuals(fade);
			view.draw();
			if(sample_fog(1) == unknown || sample_fog(2) != observed) throw std::runtime_error("Visibility missed its final snapshot");
			fog[2] = preview_visibility::visible;
			view.set_visibility(2, fog, fade);
			view.draw();
			if(sample_fog(1) != unknown || sample_fog(2) != observed)
				throw std::runtime_error("Observer switch retained old visibility");
			view.set_visibility(0, {});
			view.draw();
			if(sample_fog(1) != explored || sample_fog(2) != observed)
				throw std::runtime_error("Clearing visibility did not restore the map");
			const auto edge = view.screen(43.f / 129.f, .25f);
			std::array<unsigned char, 36> on{}, off{};
			glReadPixels(edge.x - 4, view.dock() + view.height - 1 - edge.y, 9, 1, GL_RGBA, GL_UNSIGNED_BYTE, on.data());
			SendMessageW(view.hwnd, WM_KEYDOWN, 'B', 0);
			view.draw();
			glReadPixels(edge.x - 4, view.dock() + view.height - 1 - edge.y, 9, 1, GL_RGBA, GL_UNSIGNED_BYTE, off.data());
			if(on == off || on.front() != off.front() || on[32] != off[32] ||
					view.pick(edge.x - 3, edge.y) != 1 || view.pick(edge.x + 3, edge.y) != 2)
				throw std::runtime_error("Synthetic boundary compositing or raster picking failed");
			SendMessageW(view.hwnd, WM_KEYDOWN, 'B', 0);
			for(float zoom : {.3f, 2.f}) {
				state.map_state.pos = {43.f / 129.f, .25f};
				state.map_state.zoom = zoom;
				const auto at = view.screen(43.f / 129.f, .25f);
				const auto yellow_outline = [&] {
					view.draw();
					std::array<std::array<uint8_t, 4>, 7> pixels{};
					glReadPixels(at.x - 3, view.dock() + view.height - 1 - at.y, GLsizei(pixels.size()), 1,
						GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					return std::any_of(pixels.begin(), pixels.end(), [](auto const& pixel) {
						return pixel[0] >= 200 && pixel[1] >= 170 && pixel[2] < 130 && pixel[0] - pixel[2] > 90; // EU4's gold glow
					});
				};
				// The selection glow keeps EU4's map-space width, so it is checked close in; a selected country is not outlined.
				view.selected = 1;
				if(zoom > 1.f && !yellow_outline()) {
					std::array<std::array<uint8_t, 4>, 7> pixels{};
					glReadPixels(at.x - 3, view.dock() + view.height - 1 - at.y, GLsizei(pixels.size()), 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					std::string seen;
					for(auto const& pixel : pixels) seen += " " + std::to_string(pixel[0]) + "," + std::to_string(pixel[1]) + "," + std::to_string(pixel[2]);
					throw std::runtime_error("Selected province glow missing:" + seen);
				}
				view.selected = 0;
				view.country = 1;
				if(yellow_outline()) throw std::runtime_error("Selecting a country outlined it (EU4 draws no country outline)");
				view.country = 0;
				if(yellow_outline() || view.pick(at.x - 2, at.y) != 1 || view.pick(at.x + 2, at.y) != 2)
					throw std::runtime_error("Outline selection affected geometry or persisted after deselection");
			}
			view.fit();
			view.pan(.11f, 0);
			view.zoom(1.22f);
			view.draw();
			view.check(.5f, .25f, 2);
			const auto p = view.screen(.5f, .25f);
			view.select(p.x, p.y);
			if(province::to_map_id(state.map_state.get_selected_province()) != 2)
				throw std::runtime_error("Selecting a province did not update engine state");
			view.remember();
			const auto saved_date = state.current_date;
			auto saved_hash = state.get_save_checksum();
			if(!advance_module_day(state) || state.current_date == saved_date)
				throw std::runtime_error("Synthetic calendar did not advance");
			view.restore();
			if(state.current_date != saved_date || !saved_hash.is_equal(state.get_save_checksum()))
				throw std::runtime_error("Synthetic save/load changed serialized state");
			}
#ifdef MERCATOR_EU4_PREVIEW
			if(eu4) {
				view.capture(output);
				const auto& sdk = imported->snapshot;
				if(sdk.map.width != 5632 || sdk.map.height != 2048 ||
					std::find(state.map_state.map_data.province_id_map.begin(), state.map_state.map_data.province_id_map.end(), uint16_t(0))
						!= state.map_state.map_data.province_id_map.end())
					throw std::runtime_error("Unexpected vanilla EU4 dimensions or unmapped pixels");
				auto const& camera = state.map_state;
				auto sample = [&](unsigned original, float x, float y) {
					const auto compact = imported->source_to_map.at(original);
					if(!compact || imported->map_to_source.at(compact) != original)
						throw std::runtime_error("EU4 province crosswalk mismatch");
					state.map_state.pos = {x, y};
					state.map_state.zoom = 18.f;
					const auto p = view.screen(x, y);
					if(view.pick(p.x, p.y) != compact)
						throw std::runtime_error("EU4 original province selection mismatch: " + std::to_string(original));
					view.draw();
					view.check(x, y, compact);
					SendMessageW(view.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
					if(province::to_map_id(state.map_state.get_selected_province()) != compact)
						throw std::runtime_error("EU4 engine selection mismatch");
					wchar_t displayed[512]{};
					GetWindowTextW(view.panel, displayed, int(std::size(displayed)));
					const auto label = std::wstring_view(displayed);
					if(!label.starts_with(L"1444-11-11") || label.find(L"Province " + std::to_wstring(original)) == std::wstring_view::npos)
						throw std::runtime_error("EU4 selection detail or date missing");
					view.selected = 0;
				};
				for(const auto& [id, tag] : {std::pair{1u, "SWE"}, {183u, "FRA"}, {236u, "ENG"},
						{151u, "BYZ"}, {735u, "KOR"}}) {
					const auto& city = sdk.geography.city(id);
					const auto& owner = sdk.countries.at(sdk.owner.at(id));
					const auto compact = imported->source_to_map.at(id);
					const auto nation = state.world.province_get_nation_from_province_ownership(province::from_map_id(compact));
					if(owner.tag != tag || !nation || state.world.nation_get_color(nation) !=
							rgb(owner.color[0], owner.color[1], owner.color[2]))
						throw std::runtime_error("EU4 capital ownership mismatch");
					// A city position can lie within a pixel of its province's border, where any sub-pixel difference between
					// projection and picking flips the result; sample the nearest pixel whose 5 x 5 block is all the province.
					const auto& ids = camera.map_data;
					const int cx = int(city.x), cy = int(city.image_y(sdk.map.height));
					const auto inside = [&](int x, int y) {
						for(int dy = -2; dy <= 2; ++dy) for(int dx = -2; dx <= 2; ++dx) {
							const int px = x + dx, py = y + dy;
							if(px < 0 || py < 0 || px >= int(ids.size_x) || py >= int(ids.size_y) ||
									ids.province_id_map[size_t(py) * ids.size_x + px] != compact) return false;
						}
						return true;
					};
					glm::ivec2 interior{-1, -1};
					for(int radius = 0; radius <= 12 && interior.x < 0; ++radius)
						for(int dy = -radius; dy <= radius && interior.x < 0; ++dy) for(int dx = -radius; dx <= radius; ++dx)
							if(std::max(std::abs(dx), std::abs(dy)) == radius && inside(cx + dx, cy + dy)) { interior = {cx + dx, cy + dy}; break; }
					if(interior.x < 0) throw std::runtime_error("EU4 capital has no interior near its city position");
					sample(id, (interior.x + .5f) / sdk.map.width, (interior.y + .5f) / sdk.map.height);
				}
				const auto& raster = camera.map_data;
				bool tested_sea = false;
				for(unsigned y = 1; y + 1 < raster.size_y && !tested_sea; ++y) {
					for(unsigned x = 1; x + 1 < raster.size_x; ++x) {
						const auto offset = size_t(y) * raster.size_x + x;
						const auto compact = raster.province_id_map[offset];
						const auto original = imported->map_to_source.at(compact);
						if(!sdk.map.provinces[original].sea || sdk.map.provinces[original].lake ||
								raster.province_id_map[offset + 1] != compact ||
								raster.province_id_map[offset + raster.size_x] != compact) continue;
						if(province::from_map_id(compact).index() < state.province_definitions.first_sea_province.index())
							throw std::runtime_error("EU4 water classification mismatch");
						const glm::vec2 sample_point{(x + .5f) / raster.size_x, (y + .5f) / raster.size_y};
						sample(original, sample_point.x, sample_point.y);
						const auto ocean_point = view.screen(sample_point.x, sample_point.y);
						const auto previous_water = view.water;
						view.water.color = {.2f, .36f, .54f};
						view.draw();
						std::array<unsigned char, 4> tinted{};
						glReadPixels(ocean_point.x, view.dock() + view.height - 1 - ocean_point.y, 1, 1,
							GL_RGBA, GL_UNSIGNED_BYTE, tinted.data());
						if(rgb(tinted[0], tinted[1], tinted[2]) == ocean || view.pick(ocean_point.x, ocean_point.y) != compact)
							throw std::runtime_error("Configurable rendering did not tint the ocean independently of its province ID");
						view.water = previous_water;
						tested_sea = true;
						break;
					}
				}
				if(!tested_sea) throw std::runtime_error("No EU4 sea sample was available");

				const auto france = sdk.owner.at(183);
				view.controls.combo_select(france);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(country_combo, CBN_SELCHANGE),
					reinterpret_cast<LPARAM>(view.controls.combo));
				const auto paris = imported->source_to_map.at(183);
				auto const& french = data.catalog.countries.at(france);
				const auto current_row = SendMessageW(view.controls.combo, CB_GETCURSEL, 0, 0);
				if(current_row == CB_ERR || SendMessageW(view.controls.combo, CB_GETITEMDATA, WPARAM(current_row), 0) != LRESULT(france))
					throw std::runtime_error("The native country selector row does not match France");
				if(view.country != france || state.local_player_nation != french.nation || view.selected != paris ||
						french.label.find(L"France") == std::wstring::npos || data.catalog.names.at(paris) != L"Paris")
					throw std::runtime_error("EU4 country selector did not focus the localized French capital");
				// EU4 names a province after its owner: Lithuanian Kovno is Kaunas (lithuanian.txt), Polish Krakow is
				// Kraków (polish.txt); France keeps the localized Paris.
				{
					const auto kovno = imported->source_to_map.at(1936), krakow = imported->source_to_map.at(262);
					if(data.catalog.names.at(kovno) != L"Kovno" || data.catalog.province_name(kovno) != L"Kaunas" ||
							data.catalog.province_name(krakow) != L"Krak\u00f3w" || data.catalog.province_name(paris) != L"Paris")
						throw std::runtime_error("Province names did not follow their owner's province name files");
				}
				BITMAP flag{};
				wchar_t development[16]{};
				GetWindowTextW(view.controls.development_total, development, int(std::size(development)));
				if(data.catalog.development_sprite.empty())
					throw std::runtime_error("EU4 development control did not resolve its local DDS");
				if(!view.controls.development_bitmap)
					throw std::runtime_error("EU4 native interface did not load the development DDS bitmap");
				if(std::wstring_view(development) != std::to_wstring(data.catalog.development.at(paris)))
					throw std::runtime_error("EU4 native interface displayed the wrong development total");
				const auto check_flag = [&]() {
					if(!view.controls.flag_bitmap || !SendMessageW(view.controls.flag, STM_GETIMAGE, IMAGE_BITMAP, 0) ||
							GetObjectW(view.controls.flag_bitmap, sizeof(flag), &flag) != sizeof(flag))
						throw std::runtime_error("EU4 flag was not loaded into the country panel");
				};
				check_flag();
				const auto& england = data.catalog.countries.at(sdk.owner.at(236));
				state.map_state.pos = england.position;
				auto london = view.screen(england.position.x, england.position.y);
				SendMessageW(view.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(london.x, london.y));
				if(!IsWindowEnabled(view.controls.owner))
					throw std::runtime_error("EU4 owner selection was disabled on London");
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(use_owner, BN_CLICKED),
					reinterpret_cast<LPARAM>(view.controls.owner));
				if(state.local_player_nation != england.nation || view.selected != imported->source_to_map.at(236))
					throw std::runtime_error("EU4 select-owner control did not choose England");
				view.choose_country(france);
				for(int i = 0; i < 2; ++i) {
					const auto before = camera.zoom;
					SendMessageW(view.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
					// The wheel eases toward its target zoom; a second of visual time settles it.
					view.ease_zoom(1.f);
					const auto pt = view.screen(french.position.x, french.position.y);
					SendMessageW(view.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
					if(camera.zoom <= before || view.selected != paris)
						throw std::runtime_error("EU4 wheel zoom or capital picking failed");
				}

				state.map_state.pos.x = .99f;
				const auto y_before = camera.pos.y;
				SendMessageW(view.hwnd, WM_MBUTTONDOWN, MK_MBUTTON, MAKELPARAM(400, 150));
				SendMessageW(view.hwnd, WM_MOUSEMOVE, MK_MBUTTON, MAKELPARAM(100, 180));
				SendMessageW(view.hwnd, WM_MBUTTONUP, 0, MAKELPARAM(100, 180));
				if(view.dragging || camera.pos.x >= .1f || camera.pos.y >= y_before)
					throw std::runtime_error("EU4 mouse drag did not pan and wrap");

				RECT before_dpi{};
				GetWindowRect(view.hwnd, &before_dpi);
				const UINT native_dpi = view.controls.dpi;
				for(UINT dpi : {96u, 144u, 192u}) {
					const RECT placement{50, 50, 50 + MulDiv(770, int(dpi), 96), 50 + MulDiv(530, int(dpi), 96)};
					SendMessageW(view.hwnd, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&placement));
					view.resize_client();
					RECT client{};
					GetClientRect(view.hwnd, &client);
					for(HWND control : {view.controls.combo, view.controls.owner, view.controls.fit,
							view.controls.fullscreen, view.controls.markers, view.controls.flag, view.controls.play,
							view.controls.slower, view.controls.faster, view.controls.save, view.controls.load,
							view.controls.sites, view.controls.map_mode, view.controls.development_icon,
							view.controls.development_total, view.controls.country_view, view.controls.government_icon, view.panel}) {
						RECT bounds{};
						GetWindowRect(control, &bounds);
						MapWindowPoints(HWND_DESKTOP, view.hwnd, reinterpret_cast<POINT*>(&bounds), 2);
						if(bounds.top < view.height || bounds.left < 0 || bounds.right > client.right ||
								(control != view.controls.combo && bounds.bottom > client.bottom))
							throw std::runtime_error("EU4 panel exceeds client at DPI " + std::to_string(dpi));
					}
					check_flag();
					if(view.controls.dpi != dpi || flag.bmWidth != view.controls.scale(54))
						throw std::runtime_error("EU4 flag did not scale with the panel DPI");
				}
				SendMessageW(view.hwnd, WM_DPICHANGED, MAKEWPARAM(native_dpi, native_dpi),
					reinterpret_cast<LPARAM>(&before_dpi));
				RECT normal{}, restored{};
				GetWindowRect(view.hwnd, &normal);
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_F11, 0);
				if(!view.fullscreen || !(GetWindowLongPtrW(view.hwnd, GWL_STYLE) & WS_POPUP))
					throw std::runtime_error("EU4 fullscreen did not enter borderless mode");
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_F11, 0);
				GetWindowRect(view.hwnd, &restored);
				if(view.fullscreen || !EqualRect(&normal, &restored))
					throw std::runtime_error("EU4 fullscreen did not restore the window bounds");

				SendMessageW(view.controls.markers, BM_SETCHECK, BST_CHECKED, 0);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(show_capitals, BN_CLICKED),
					reinterpret_cast<LPARAM>(view.controls.markers));
				view.choose_country(france);
				state.map_state.zoom = 3.6f;
				view.draw();
				const auto capital_pixel = view.screen(french.position.x, french.position.y);
				std::array<unsigned char, 4> cap{};
				glReadPixels(capital_pixel.x, view.dock() + view.height - 1 - capital_pixel.y, 1, 1, GL_RGBA,
					GL_UNSIGNED_BYTE, cap.data());
				if(!view.markers || view.marker_points.empty() || cap[0] != 255 || cap[1] < 185 || cap[1] > 192 || cap[2] > 70)
					throw std::runtime_error("EU4 capital map overlay did not render at Paris");
				auto interaction_output = output;
				interaction_output.replace_filename(output.stem().wstring() + L"-capitals.bmp");
				SendMessageW(view.hwnd, WM_KEYDOWN, 'N', 0);
				if(!view.captions || !view.labels.uses_installed_font() || view.labels.atlas_last_mip() != 10)
					throw std::runtime_error("Installed EU4 map typography did not load");
				const auto find_france_label = [&] {
					return std::ranges::find_if(view.labels.records(), [=](auto const& item) { return item.country == france; });
				};
				for(float level : {3.6f, 5.8f, 9.f}) {
					state.map_state.zoom = level;
					view.draw();
					if(find_france_label() != view.labels.records().end()) break;
				}
				const auto record = find_france_label();
				if(record == view.labels.records().end()) throw std::runtime_error("France label did not fit its country");
				const auto caption = record->bounds;
				const auto generation = view.labels.layout_generation();
				const auto caption_width = caption.right - caption.left, caption_height = caption.bottom - caption.top;
				std::vector<uint8_t> before_text(size_t(caption_width) * caption_height * 4), after_text(before_text.size());
				const auto read_caption = [&](auto& pixels) {
					glReadPixels(caption.left, view.dock() + view.height - caption.bottom, caption_width, caption_height,
						GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				read_caption(after_text);
				view.captions = false;
				view.draw();
				read_caption(before_text);
				view.captions = true;
				view.draw();
				if(before_text == after_text || view.labels.layout_generation() != generation)
					throw std::runtime_error("EU4 country label framebuffer or cached layout mismatch");
				view.capture(interaction_output);
				interaction_output.replace_filename(output.stem().wstring() + L"-interface.bmp");
				view.capture(interaction_output, true);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(country_details, BN_CLICKED), 0);
				wchar_t profile[1024]{};
				GetWindowTextW(view.panel, profile, int(std::size(profile)));
				const auto historical = std::wstring_view(profile);
				if(!view.country_panel || historical.find(L"Charles VII") == historical.npos ||
						historical.find(L"Government monarchy") == historical.npos)
					throw std::runtime_error("Historical country panel showed the wrong information");
				if(!view.controls.government_bitmap || data.catalog.government_sprite.frames != 2)
					throw std::runtime_error("Installed framed government sprite did not render");
				if(!view.controls.tooltip) throw std::runtime_error("Native tooltip window could not be initialized");
				const auto tool_count = SendMessageW(view.controls.tooltip, TTM_GETTOOLCOUNT, 0, 0);
				if(tool_count != 7) throw std::runtime_error("Unexpected native tooltip registration count: " + std::to_string(tool_count));
				interaction_output.replace_filename(output.stem().wstring() + L"-profile.bmp");
				view.capture(interaction_output, true);
				SendMessageW(view.hwnd, WM_KEYDOWN, 'I', 0);
				if(view.country_panel) throw std::runtime_error("Could not return to province details");
				SendMessageW(view.hwnd, WM_KEYDOWN, 'N', 0);
				view.markers = false;
				view.selected = 0;
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(toggle_map_mode, BN_CLICKED), 0);
				if(!view.terrain || view.terrain_mix != 0.f)
					throw std::runtime_error("Installed EU4 terrain textures could not be enabled");
				view.advance_visuals(std::chrono::milliseconds(90));
				if(std::abs(view.terrain_mix - .5f) > .001f) throw std::runtime_error("Terrain transition advanced at the wrong rate");
				view.advance_visuals(std::chrono::milliseconds(90));
				view.draw();
				std::array<unsigned char, 4> terrain_pixel{};
				glReadPixels(capital_pixel.x, view.dock() + view.height - 1 - capital_pixel.y, 1, 1, GL_RGBA,
					GL_UNSIGNED_BYTE, terrain_pixel.data());
				if(rgb(terrain_pixel[0], terrain_pixel[1], terrain_pixel[2]) == data.colors.at(paris))
					throw std::runtime_error("EU4 terrain mode did not change the Paris framebuffer pixel");
				interaction_output.replace_filename(output.stem().wstring() + L"-terrain.bmp");
				view.capture(interaction_output);
				SendMessageW(view.hwnd, WM_KEYDOWN, 'M', 0);
				view.advance_visuals(std::chrono::milliseconds(180));
				if(view.terrain || view.terrain_mix != 0.f) throw std::runtime_error("EU4 political map did not restore");

				const auto find_site = [&](unsigned id, preview_site_type type) {
					const auto it = std::find_if(data.catalog.sites.begin(), data.catalog.sites.end(),
						[&](auto const& site) { return site.original_id == id && site.type == type; });
					if(it == data.catalog.sites.end())
						throw std::runtime_error("EU4 historical site missing for province " + std::to_string(id));
					return it->position;
				};
				find_site(1, preview_site_type::city);
				find_site(1, preview_site_type::port);
				const auto genoa_fort = find_site(101, preview_site_type::fort);
				const auto& genoa = data.catalog.countries.at(sdk.owner.at(101));
				if(!genoa.has_label_anchor || glm::distance(genoa.label_anchor, genoa_fort) > .025f)
					throw std::runtime_error("Genoa's label anchor ignored its capital-connected territory");
				using mercator::eu4::script::parse;
				if(historical_fort_level(parse("fort_15th=yes 1451.1.1={ fort_15th=yes } 1444.11.11={ fort_15th=no }"), 14441111) ||
						historical_fort_level(parse("1444.11.11={ fort_15th=yes } 1444.10.11={ fort_15th=no }"), 14441111) != 1)
					throw std::runtime_error("EU4 fort history date order failed");
				state.map_state.pos = genoa_fort;
				state.map_state.zoom = 11.f;
				SendMessageW(view.controls.sites, BM_SETCHECK, BST_CHECKED, 0);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(toggle_sites, BN_CLICKED), 0);
				view.draw();
				const auto fort = view.screen(genoa_fort.x, genoa_fort.y);
				std::array<unsigned char, 4> fort_pixel{};
				glReadPixels(fort.x, view.dock() + view.height - 1 - fort.y + view.controls.scale(10),
					1, 1, GL_RGBA, GL_UNSIGNED_BYTE, fort_pixel.data());
				if(fort_pixel[0] < 235 || fort_pixel[1] < 100 || fort_pixel[1] > 130 || fort_pixel[2] > 70)
					throw std::runtime_error("EU4 fort marker was not drawn at Genoa");
				interaction_output.replace_filename(output.stem().wstring() + L"-sites.bmp");
				view.capture(interaction_output);

				const auto verify_mesh = [&](unsigned id, preview_site_type type) {
					const auto match = std::find_if(data.catalog.sites.begin(), data.catalog.sites.end(),
						[&](auto const& site) { return site.original_id == id && site.type == type; });
					if(match == data.catalog.sites.end() || match->model >= data.catalog.models.size())
						throw std::runtime_error("No installed building model matches province " + std::to_string(id));
					state.map_state.pos = match->position;
					state.map_state.zoom = 36.f;
					const auto check_point = view.screen(match->position.x, match->position.y);
					std::array<unsigned char, 4 * 96 * 96> plain{}, with_mesh{};
					const auto inspect = [&](auto& pixels) {
						glReadPixels(check_point.x - 48, view.dock() + view.height - check_point.y - 42,
							96, 96, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					};
					view.sites = false;
					view.draw();
					inspect(plain);
					view.sites = true;
					view.draw();
					if(!view.models.ready(match->model))
						throw std::runtime_error("Installed building mesh failed for province " + std::to_string(id) +
							": " + view.models.error(match->model));
					inspect(with_mesh);
					if(plain == with_mesh) throw std::runtime_error("Installed model did not render to the framebuffer");
					return match->position;
				};
				verify_mesh(1, preview_site_type::city);
				verify_mesh(1, preview_site_type::port);
				verify_mesh(101, preview_site_type::fort);
				interaction_output.replace_filename(output.stem().wstring() + L"-models.bmp");
				view.capture(interaction_output);
				view.switch_map_mode();
				view.advance_visuals(std::chrono::milliseconds(180));
				view.draw();
				interaction_output.replace_filename(output.stem().wstring() + L"-terrain-models.bmp");
				view.capture(interaction_output);
				const auto& foliage = data.catalog.foliage;
				const glm::vec2 near_stockholm{.553f, .160f};
				const auto tree_distance = [&](auto const& tree) {
					return glm::distance(tree.position, near_stockholm) + (tree.species == 6 || tree.species == 7 ? 0.f : 1.f);
				};
				const auto nearest = std::min_element(foliage.begin(), foliage.end(), [&](auto const& a, auto const& b) {
					return tree_distance(a) < tree_distance(b);
				});
				if(nearest == foliage.end()) throw std::runtime_error("Installed tree raster resolved no foliage");
				state.map_state.pos = nearest->position;
				state.map_state.zoom = 28.f;
				const auto tree_point = view.screen(nearest->position.x, nearest->position.y);
				std::array<unsigned char, 4 * 56 * 56> no_tree{}, with_tree{};
				const auto tree_region = [&](auto& pixels) {
					glReadPixels(tree_point.x - 28, view.dock() + view.height - tree_point.y - 26, 56, 56,
						GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				SendMessageW(view.hwnd, WM_KEYDOWN, 'V', 0);
				view.draw();
				tree_region(no_tree);
				SendMessageW(view.hwnd, WM_KEYDOWN, 'V', 0);
				view.draw();
				tree_region(with_tree);
				if(!view.models.ready(nearest->model))
					throw std::runtime_error("Local tree variant could not load: " + view.models.error(nearest->model));
				if(no_tree == with_tree) throw std::runtime_error("Local tree geometry did not change the framebuffer");
				if(!view.tree_tint) throw std::runtime_error("The installed foliage tint texture did not load");
				view.use_tree_tint = false;
				view.draw();
				tree_region(no_tree);
				view.use_tree_tint = true;
				view.draw();
				if(no_tree == with_tree) throw std::runtime_error("The installed foliage tint did not affect rendered materials");
				interaction_output.replace_filename(output.stem().wstring() + L"-trees.bmp");
				view.capture(interaction_output);
				view.use_tree_geography = false;
				view.draw();
				tree_region(no_tree);
				view.use_tree_geography = true;
				if(no_tree == with_tree) throw std::runtime_error("Geographic foliage modulation is missing");
				if(!data.catalog.foliage_calendar.loaded || !view.tree_season)
					throw std::runtime_error("Stock tree calendar or seasonal palette is missing");
				const auto winter = data.catalog.foliage_calendar.column({1445, 1, 5});
				const auto summer = data.catalog.foliage_calendar.column({1445, 7, 15});
				const auto late_summer = data.catalog.foliage_calendar.column({1445, 9, 15});
				if(winter <= 0.f || winter >= 1.f || summer <= 4.f || summer >= 5.f || late_summer != 5.f)
					throw std::runtime_error("Tree calendar failed New Year or summer transition checks");
				const auto old_date = state.current_date;
				state.current_date = sys::date({1445, 7, 15}, state.start_date);
				view.draw();
				tree_region(no_tree);
				state.current_date = old_date;
				if(no_tree == with_tree) throw std::runtime_error("Date changed without affecting the sampled broadleaf trees");

				for(const auto& target : preview_foliage_targets) {
					state.map_state.pos = target.center;
					state.map_state.zoom = 16.f;
					view.draw();
					const auto adaptive = view.models.foliage_stats();
					view.finest_foliage = true;
					view.draw();
					const auto finest = view.models.foliage_stats();
					view.finest_foliage = false;
					if(!adaptive.instances || adaptive.instances != finest.instances || adaptive.candidates >= foliage.size() ||
							adaptive.triangles >= finest.triangles)
						throw std::runtime_error("Tree LOD fixture failed near " + simple_fs::native_to_utf8(target.name));
				}
				state.map_state.pos = {.72f, .16f};
				state.map_state.zoom = 10.f;
				view.switch_map_mode();
				view.light_terrain = true;
				view.terrain_mix = 0.f;
				view.draw();
				// Trees stand only in the terrain map mode (the owner's observation of EU4).
				if(view.models.foliage_stats().instances)
					throw std::runtime_error("The political map drew trees");
				view.light_terrain = false;
				view.advance_visuals(std::chrono::milliseconds(180));

				struct rig_fixture { wchar_t const* mesh; wchar_t const* motion; std::string_view attachment; };
				const std::array fixtures{
					rig_fixture{L"Units/western_generic_01_type1.mesh", L"Units/animation/polearm_twohanded_idle.anim", "Right_hand_node"},
					rig_fixture{L"Units/cavalry_horse_03.mesh", L"Units/animation/cavalry_horse_moving.anim", ""},
					rig_fixture{L"Units/artillery.mesh", L"Units/animation/artillery_attack.anim", "cannon_muzzle"},
					rig_fixture{L"ships/early_carrack.mesh", L"ships/early_carrack_idle.anim", "gun_01"}};
				const auto asset_root = data.catalog.root / L"gfx" / L"models";
				for(auto const& fixture : fixtures) {
					const auto model_path = asset_root / fixture.mesh;
					try {
						const auto model = read_pdx_asset(model_path);
						const auto motion = read_pdx_asset(asset_root / fixture.motion);
						for(auto const& part : read_pdx_static_mesh(model))
							if(!std::filesystem::is_regular_file(model_path.parent_path() / part.diffuse))
								throw std::runtime_error("Unresolved installed diffuse material " + part.diffuse);
						validate_pdx_rig(model, motion, fixture.attachment);
					} catch(std::exception const& error) {
						throw std::runtime_error(model_path.filename().string() + ": " + error.what());
					}
				}
				SendMessageW(view.controls.sites, BM_SETCHECK, BST_UNCHECKED, 0);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(toggle_sites, BN_CLICKED), 0);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(fit_map, BN_CLICKED), reinterpret_cast<LPARAM>(view.controls.fit));
				if(camera.pos != glm::vec2(.5f) || camera.zoom != view.fit_zoom())
					throw std::runtime_error("EU4 fit-map control did not restore the world view");
				const auto initial_date = state.current_date;
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(faster_clock, BN_CLICKED), 0);
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(faster_clock, BN_CLICKED), 0);
				SendMessageW(view.hwnd, WM_KEYDOWN, VK_SPACE, 0);
				// A long frame runs one day and keeps at most one period in hand (preview_clock): 640 ms at speed 3 (250 ms a day)
				// gives a day and keeps 249 ms, which the next 111 ms complete.
				view.update_calendar(std::chrono::milliseconds(640));
				if(!view.clock.running || view.clock.speed != 3 || state.current_date != initial_date + 1)
					throw std::runtime_error("EU4 calendar progression or speed controls failed");
				auto test_save = output;
				test_save += L".state";
				view.preview_save = test_save;
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(save_preview, BN_CLICKED), 0);
				view.update_calendar(std::chrono::milliseconds(111));
				if(state.current_date != initial_date + 2) throw std::runtime_error("EU4 calendar lost a fractional tick");
				view.choose_country(sdk.owner.at(236));
				SendMessageW(view.hwnd, WM_COMMAND, MAKEWPARAM(load_preview, BN_CLICKED), 0);
				view.update_calendar(std::chrono::seconds(5));
				if(view.clock.running || view.clock.speed != 3 || state.current_date != initial_date + 1 ||
						view.country != france || state.local_player_nation != french.nation)
					throw std::runtime_error("EU4 save/load did not recover the paused calendar and country");
				{
					std::ofstream invalid(test_save, std::ios::trunc);
					invalid << "mercator-world-preview 1 14441111 0 FRA 3\n";
				}
				if(view.read_preview(test_save) || state.current_date != initial_date + 1 || view.country != france)
					throw std::runtime_error("Invalid EU4 preview save changed the world");
				view.clock.set_speed(preview_clock::max_speed);
				if(!view.write_preview(test_save)) throw std::runtime_error("Could not save speed five");
				view.clock.set_speed(1);
				if(!view.read_preview(test_save) || view.clock.running || view.clock.speed != preview_clock::max_speed ||
						state.current_date != initial_date + 1)
					throw std::runtime_error("EU4 preview save did not restore speed five while paused");
				DeleteFileW(test_save.c_str());
				view.clock.set_speed(3);
				if(!view.relief.available() || !view.ground_textures[0] || !view.ground_textures[1])
					throw std::runtime_error("Installed heightmap, world normals or material atlas did not load");
				if(std::abs(glm::length(view.lighting.sun) - 1.f) > .0001f || glIsEnabled(GL_FRAMEBUFFER_SRGB))
					throw std::runtime_error("EU4 directional lighting or framebuffer color state is invalid");
				const auto wallis = imported->source_to_map.at(1871);
				const auto& limits = sdk.map.provinces.at(1871);
				glm::vec2 ridge{};
				float maximum = 0.f;
				// The highest point with two pixels of Wallis all round, so whole-pixel screen rounding cannot reach a neighbour
				// (peaks often sit on province borders).
				for(unsigned y = limits.min_y + 2; y + 2 <= limits.max_y; ++y) {
					for(unsigned x = limits.min_x + 2; x + 2 <= limits.max_x; ++x) {
						const auto& ids = raster.province_id_map;
						bool interior = true;
						for(int dy = -2; dy <= 2 && interior; ++dy) for(int dx = -2; dx <= 2; ++dx)
							if(ids[size_t(int(y) + dy) * raster.size_x + size_t(int(x) + dx)] != wallis) { interior = false; break; }
						if(!interior) continue;
						const glm::vec2 position{(x + .5f) / raster.size_x, (y + .5f) / raster.size_y};
						const float altitude = view.relief.at(position.x, position.y);
						if(altitude > maximum) { maximum = altitude; ridge = position; }
					}
				}
				if(maximum < 3.f) throw std::runtime_error("The Alpine height grid did not contain significant relief");
				state.map_state.pos = ridge;
				state.map_state.zoom = 26.f;
				const auto flat = view.screen(ridge.x, ridge.y);
				view.raised_terrain = true;
				const auto raised = view.screen(ridge.x, ridge.y);
				if(raised.y >= flat.y - 3 || view.pick(raised.x, raised.y) != wallis)
					throw std::runtime_error("Elevation projection did not preserve Alpine province picking");
				for(float u : {0.f, .113f, ridge.x, .5f, .9997f, 1.f}) for(float v : {.0001f, .068f, ridge.y, .5f, .996f}) {
					for(float scale : {.16f / float(sdk.map.height), 1.f / float(sdk.map.height)}) {
						const auto projected = v - scale * view.relief.at(u, v);
						if(std::abs(view.relief.unproject_y(u, projected, scale) - v) > .000002f)
							throw std::runtime_error("Displaced grid inversion did not round trip");
					}
				}
				view.selected = 0;
				view.draw();
				view.check(ridge.x, ridge.y, wallis);
				view.light_terrain = true;
				view.draw();
				const auto political_sample = [&](auto& pixels) {
					glReadPixels(raised.x - 8, view.dock() + view.height - 8 - raised.y,
						16, 16, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				std::array<uint8_t, 4 * 16 * 16> with_atlas{}, without_atlas{}, without_normals{};
				political_sample(with_atlas);
				view.detail_terrain = false;
				view.draw();
				political_sample(without_atlas);
				view.detail_terrain = true;
				const auto detail_normals = std::exchange(view.ground_textures[3], 0);
				view.draw();
				political_sample(without_normals);
				view.ground_textures[3] = detail_normals;
				if(with_atlas == without_atlas || with_atlas != without_normals || view.pick(raised.x, raised.y) != wallis)
					throw std::runtime_error("Political terrain contribution or relief picking mismatch");
				for(const auto original : {1794u, 1095u}) {
					const auto& geo = sdk.map.provinces.at(original);
					const auto compact = imported->source_to_map.at(original);
					if(!compact || geo.wasteland != (original == 1794) || sdk.owner.at(original) ||
							data.catalog.political_colors[compact] >> 24 != 0)
						throw std::runtime_error("Political map lost unpainted province classification");

					std::optional<glm::vec2> interior;
					for(unsigned y = geo.min_y + 1; y < geo.max_y && !interior; ++y)
						for(unsigned x = geo.min_x + 1; x < geo.max_x && !interior; ++x) {
							const auto& ids = raster.province_id_map;
							const auto offset = size_t(y) * raster.size_x + x;
							// Land under EU4's water plane shows the sea (the Falklands are a quarter submerged), so the
							// sample is a texel standing well above it, away from the traced coast.
							const auto& heights = view.relief.heights;
							const bool dry = heights.empty() || (heights[offset] >= 96 && heights[offset - 1] >= 96 &&
								heights[offset + 1] >= 96 && heights[offset - raster.size_x] >= 96 && heights[offset + raster.size_x] >= 96);
							if(dry && ids[offset] == compact && ids[offset - 1] == compact && ids[offset + 1] == compact &&
									ids[offset - raster.size_x] == compact && ids[offset + raster.size_x] == compact)
								interior = glm::vec2((x + .5f) / raster.size_x, (y + .5f) / raster.size_y);
						}
					if(!interior) throw std::runtime_error("No interior terrain sample for province " + std::to_string(original));
					state.map_state.pos = *interior;
					const auto center = view.screen(interior->x, interior->y);
					const auto read = [&] {
						view.draw();
						std::array<uint8_t, 4> pixel{};
						glReadPixels(center.x, view.dock() + view.height - 1 - center.y,
							1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
						return pixel;
					};
					const auto political = read();
					view.terrain_mix = 1.f;
					const auto natural_terrain = read();
					view.terrain_mix = 0.f;
					if(view.pick(center.x, center.y) != compact || political != natural_terrain ||
							rgb(political[0], political[1], political[2]) == data.colors[compact])
						throw std::runtime_error("Political view failed to preserve unpainted terrain or province picking");
				}

				for(const auto [original, owner_tag] : {std::pair{514u, "MER"}, {2771u, "ETH"}, {4282u, "RAS"}}) {
					const auto compact = imported->source_to_map.at(original);
					const auto& history = sdk.provinces.at(original);
					if(!compact || history.owner != owner_tag || history.controller != "REB" ||
							data.catalog.occupation_colors.at(compact) != rgb(30, 30, 30))
						throw std::runtime_error("Historical occupation mismatch at " + std::to_string(original));
				}
				if(data.catalog.occupations != 3 || data.catalog.unresolved_controllers || !view.occupation_mask || !view.occupation_palette)
					throw std::runtime_error("Installed historical occupations or mask did not load");
				const auto marwar = imported->source_to_map.at(514);
				const auto& marwar_area = sdk.map.provinces.at(514);
				const glm::vec2 marwar_center{float(marwar_area.centroid_x) / sdk.map.width,
					float(marwar_area.centroid_y) / sdk.map.height};
				state.map_state.pos = marwar_center;
				const auto marwar_screen = view.screen(marwar_center.x, marwar_center.y);
				if(view.pick(marwar_screen.x, marwar_screen.y) != marwar)
					throw std::runtime_error("Occupation sample does not pick Marwar");
				constexpr int occupation_sample_size = 48;
				std::array<std::array<uint8_t, 4>, occupation_sample_size * occupation_sample_size> striped{}, plain{};
				const auto read_occupation = [&](auto& pixels) {
					view.draw();
					glReadPixels(marwar_screen.x - occupation_sample_size / 2,
						view.dock() + view.height - marwar_screen.y - occupation_sample_size / 2,
						occupation_sample_size, occupation_sample_size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				const auto mask = std::exchange(view.occupation_mask, 0);
				read_occupation(plain);
				view.occupation_mask = mask;
				read_occupation(striped);
				unsigned controller_pixels = 0, owner_pixels = 0;
				for(size_t i = 0; i < striped.size(); ++i) {
					const auto& px = striped[i];
					if(rgb(px[0], px[1], px[2]) == rgb(30, 30, 30) && striped[i] != plain[i]) ++controller_pixels;
					if(striped[i] == plain[i]) ++owner_pixels;
				}
				if(controller_pixels < 20 || owner_pixels < 20)
					throw std::runtime_error("Installed occupation alpha did not preserve alternating owner and controller color");
				auto occupation_output = output;
				occupation_output.replace_filename(output.stem().wstring() + L"-marwar-occupation.bmp");
				view.capture(occupation_output);

				if(!view.border_material[0] || !view.border_material[1] || view.border_last_level != std::array<GLint, 2>{7, 7})
					throw std::runtime_error("Installed international border DDS mip chains did not load");
				const auto earlier_zoom = state.map_state.zoom;
				state.map_state.zoom = 45.f;
				std::vector<uint8_t> plain_border(size_t(view.width) * view.height * 4), textured_border(plain_border.size());
				const auto border_pixels = [&](auto& pixels) {
					view.draw();
					glReadPixels(0, view.dock(), view.width, view.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				const auto saved_border_material = std::exchange(view.border_material, {});
				border_pixels(plain_border);
				view.border_material = saved_border_material;
				border_pixels(textured_border);
				if(plain_border == textured_border)
					throw std::runtime_error("Installed international border masks did not affect the close map");
				occupation_output.replace_filename(output.stem().wstring() + L"-international-border.bmp");
				view.capture(occupation_output);

				const auto first_water = province::to_map_id(state.province_definitions.first_sea_province);
				const auto had_sites = std::exchange(view.sites, false);
				const auto had_outlines = std::exchange(view.outlines, true);
				for(unsigned original : {101u, 1663u}) {
					const auto& geography = sdk.map.provinces.at(original);
					const auto compact = imported->source_to_map.at(original);
					const bool lake_edge = original == 1663;
					if(!compact || geography.lake != lake_edge || bool(data.catalog.lakes.at(compact)) != lake_edge)
						throw std::runtime_error("Unexpected water edge regression province");
					std::optional<glm::uvec2> crossing;
					glm::uvec2 direction{};
					for(unsigned y = unsigned(std::max(1, int(geography.min_y) - 1)); y <= geography.max_y &&
							y + 2 < raster.size_y && !crossing; ++y) {
						for(unsigned x = unsigned(std::max(1, int(geography.min_x) - 1)); x <= geography.max_x &&
								x + 2 < raster.size_x && !crossing; ++x) {
							const auto index = size_t(y) * raster.size_x + x;
							const auto& ids = raster.province_id_map;
							for(const auto step : {glm::uvec2(1, 0), glm::uvec2(0, 1)}) {
								const auto advance = step.x + step.y * raster.size_x;
								const auto across = step.y + step.x * raster.size_x;
								const auto a = ids[index], b = ids[index + advance];
								if(a == b || (a != compact && b != compact)) continue;
								const auto neighbor = a == compact ? b : a;
								if(!neighbor || (neighbor >= first_water) == lake_edge ||
										(!lake_edge && data.catalog.lakes.at(neighbor))) continue;
								if(ids[index + across] == a && ids[index + across + advance] == b &&
										ids[index - across] == a && ids[index - across + advance] == b) {
									crossing = glm::uvec2(x, y);
									direction = step;
									break;
								}
							}
						}
					}
					if(!crossing) throw std::runtime_error("No two-sided water edge sample in province " + std::to_string(original));

					const glm::vec2 dimensions(raster.size_x, raster.size_y);
					const glm::vec2 first_center = glm::vec2(*crossing) + .5f;
					const glm::vec2 edge_uv = (first_center + .5f * glm::vec2(direction)) / dimensions;
					state.map_state.pos = edge_uv;
					const auto edge_screen = view.screen(edge_uv.x, edge_uv.y);
					const auto probe_side = [&](unsigned side) {
						const auto uv_side = (first_center + float(side) * glm::vec2(direction)) / dimensions;
						const auto at_side = view.screen(uv_side.x, uv_side.y);
						return view.pick(at_side.x, at_side.y);
					};
					const auto offset = size_t(crossing->y) * raster.size_x + crossing->x;
					const auto advance = direction.x + direction.y * raster.size_x;
					if(probe_side(0) != raster.province_id_map[offset] || probe_side(1) != raster.province_id_map[offset + advance])
						throw std::runtime_error("Close water edge province picking changed");
					std::array<uint8_t, 12 * 12 * 4> no_edge{}, with_edge{};
					const auto read_edge = [&](auto& pixels) {
						view.draw();
						glReadPixels(edge_screen.x - 6, view.dock() + view.height - 6 - edge_screen.y,
							12, 12, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					};
					view.outlines = false;
					read_edge(no_edge);
					view.outlines = true;
					read_edge(with_edge);
					if(no_edge == with_edge) throw std::runtime_error("Close water edge stroke did not render");
					occupation_output.replace_filename(output.stem().wstring() +
						(lake_edge ? L"-lake-shore.bmp" : L"-coastline.bmp"));
					view.capture(occupation_output);
				}
				// A verified open-water edge between West Bermuda Sea and the Central Atlantic.
				const glm::vec2 map_size(raster.size_x, raster.size_y);
				state.map_state.zoom = .85f;
				state.map_state.pos = glm::vec2(1990.f, 740.5f) / map_size;
				const auto sea_edge = view.screen(state.map_state.pos.x, state.map_state.pos.y);
				const auto west_zone = view.screen(1978.5f / map_size.x, state.map_state.pos.y);
				const auto east_zone = view.screen(2002.5f / map_size.x, state.map_state.pos.y);
				const auto picks_zones = [&] {
					return view.pick(west_zone.x, west_zone.y) == imported->source_to_map.at(1572) &&
						view.pick(east_zone.x, east_zone.y) == imported->source_to_map.at(1582);
				};
				const auto sample_sea_edge = [&](auto& pixels) {
					view.draw();
					glReadPixels(sea_edge.x - 6, view.dock() + view.height - sea_edge.y - 6,
						12, 12, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
				};
				std::array<uint8_t, 12 * 12 * 3> sea_without_border{}, sea_with_border{};
				SendMessageW(view.hwnd, WM_KEYDOWN, 'B', 0);
				sample_sea_edge(sea_without_border);
				if(view.outlines || !picks_zones()) throw std::runtime_error("Overview sea border toggle or picking failed");
				SendMessageW(view.hwnd, WM_KEYDOWN, 'B', 0);
				sample_sea_edge(sea_with_border);
				if(!view.outlines || !picks_zones() || !std::equal(sea_with_border.begin(), sea_with_border.end(),
						sea_without_border.begin(), std::less_equal<uint8_t>{}) || sea_with_border == sea_without_border)
					throw std::runtime_error("Overview sea border did not darken the water at the province edge");
				view.outlines = had_outlines;
				view.sites = had_sites;
				state.map_state.zoom = earlier_zoom;
				const auto city = sdk.geography.city(165);
				state.map_state.pos = {city.x / sdk.map.width, city.image_y(sdk.map.height) / sdk.map.height};
				view.terrain_mix = 1.f;
				std::array<unsigned char, 4 * 20 * 40> plain_ground{}, detailed_ground{};
				const auto detail_sample = [&](auto& pixels) {
					glReadPixels(view.width / 2 - 20, view.dock() + view.height / 2 - 10, 40, 20, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				view.detail_terrain = false;
				view.draw();
				detail_sample(plain_ground);
				view.detail_terrain = true;
				view.draw();
				detail_sample(detailed_ground);
				if(plain_ground == detailed_ground) throw std::runtime_error("Installed terrain atlas did not affect the Alpine pixels");
				const auto material_normals = std::exchange(view.ground_textures[3], 0);
				view.draw();
				detail_sample(plain_ground);
				view.ground_textures[3] = material_normals;
				if(plain_ground == detailed_ground) throw std::runtime_error("Installed terrain normals did not affect the Alpine lighting");
				if(view.terrain_max_mip != 6 || !(terrain_classes.snow[0] & (1u << 16)) ||
						!(terrain_classes.water[0] & (1u << 15)) || !(terrain_classes.water[0] & (1u << 17)))
					throw std::runtime_error("Installed atlas mip chain or terrain classifications did not load");
				for(unsigned id : {78u, 134u, 361u, 183u, 236u, 2095u}) {
					const auto place = sdk.geography.city(id);
					const auto x = int(place.x), y = int(place.image_y(sdk.map.height));
					bool near_waterway = false;
					for(int dy = -22; dy <= 22 && !near_waterway; ++dy) for(int dx = -22; dx <= 22; ++dx) {
						if(x + dx < 0 || y + dy < 0 || x + dx >= int(raster.size_x) || y + dy >= int(raster.size_y)) continue;
						const auto i = size_t(y + dy) * raster.size_x + x + dx;
						const auto province = raster.province_id_map[i];
						if(sdk.geography.river_indices[i] <= 11 && province &&
								province < province::to_map_id(state.province_definitions.first_sea_province)) {
							near_waterway = true;
							break;
						}
					}
					if(!near_waterway) throw std::runtime_error("No raster river near regression province " + std::to_string(id));
				}
				view.sites = false;
				view.captions = false;
				state.map_state.zoom = 20.f;
				const auto paris_city = sdk.geography.city(183);
				state.map_state.pos = {paris_city.x / sdk.map.width, paris_city.image_y(sdk.map.height) / sdk.map.height};
				std::array<unsigned char, 4 * 160 * 160> terrain_without_river{}, terrain_with_river{};
				const auto waterway_sample = [&](auto& pixels) {
					glReadPixels(view.width / 2 - 80, view.dock() + view.height / 2 - 80, 160, 160, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				view.draw();
				waterway_sample(terrain_without_river);
				view.show_rivers = true;
				view.draw();
				waterway_sample(terrain_with_river);
				if(terrain_without_river == terrain_with_river) throw std::runtime_error("Seine geometry did not affect the framebuffer");

				view.terrain_mix = 0.f;
				state.map_state.pos = {.98f, .54f};
				state.map_state.zoom = 13.f;
				std::array<unsigned char, 4 * 32 * 32> water_before{}, water_after{};
				const auto ocean_sample = [&](auto& pixels) {
					glReadPixels(view.width / 2 - 16, view.dock() + view.height / 2 - 16, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				};
				if((!view.wave_normal && !view.refraction.source_shading) || !view.wave_noise || !view.relief.depth_texture())
					throw std::runtime_error("Installed water inputs could not load");
				view.animate_water = true;
				view.draw();
				ocean_sample(water_before);
				view.set_visual_time(std::chrono::milliseconds(350));
				view.draw();
				ocean_sample(water_after);
				if(water_before == water_after) throw std::runtime_error("Installed water noise did not animate the Pacific sample");
				if(!view.reflection) throw std::runtime_error("Installed compressed water cubemap did not load");
				const auto reflection = std::exchange(view.reflection, 0);
				view.draw();
				ocean_sample(water_before);
				view.reflection = reflection;
				if(water_before == water_after) throw std::runtime_error("Installed cubemap did not contribute to the Pacific sample");
				view.fit();

				state.map_state.pos = {.49f, .28f};
				state.map_state.zoom = 10.f;
				const auto probe = view.screen(french.position.x, french.position.y);
				const auto before_zoom = view.map_under_cursor(probe.x, probe.y);
				view.zoom(1.35f, probe.x, probe.y);
				const auto after_zoom = view.map_under_cursor(probe.x, probe.y);
				if(!before_zoom || !after_zoom || glm::distance(*before_zoom, *after_zoom) > .000002f)
					throw std::runtime_error("Cursor-centered zoom lost its terrain anchor");

				state.map_state.pos = french.position;
				state.map_state.zoom = 18.f;
				for(unsigned i = 2; i < preview_map_mode_names.size(); ++i) {
					view.select_map_mode(preview_map_mode(i));
					if(view.lit_mode()) continue; // drawn on the lit terrain like political, not in its flat palette colour
					view.draw();
					const auto pt = view.screen(french.position.x, french.position.y);
					std::array<unsigned char, 4> color{};
					glReadPixels(pt.x, view.dock() + view.height - 1 - pt.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
					if(rgb(color[0], color[1], color[2]) != data.catalog.palettes[i - 2].at(paris) || view.pick(pt.x, pt.y) != paris)
						throw std::runtime_error("Historical map mode color or original picking mismatch");
				}
				{
					using mode = preview_map_mode;
					// Use a stable interior pixel so the contour samples cannot mix adjacent categories.
					const auto anchor = [&](unsigned original) {
						const auto& bounds = sdk.map.provinces.at(original);
						const auto compact = imported->source_to_map.at(original);
						for(unsigned y = bounds.min_y + 2; y + 2 <= bounds.max_y; ++y)
							for(unsigned x = bounds.min_x + 2; x + 2 <= bounds.max_x; ++x) {
								const auto at = size_t(y) * raster.size_x + x;
								if(raster.province_id_map[at] != compact || raster.province_id_map[at - 2] != compact ||
										raster.province_id_map[at + 2] != compact || raster.province_id_map[at - 2 * raster.size_x] != compact ||
										raster.province_id_map[at + 2 * raster.size_x] != compact) continue;
								return glm::vec2((x + .5f) / raster.size_x, (y + .5f) / raster.size_y);
							}
						throw std::runtime_error("No interior sample for diagnostic map province " + std::to_string(original));
					};
					const auto sample_mode = [&](mode active, unsigned original, glm::vec2 at, uint32_t expected) {
						const auto compact = imported->source_to_map.at(original);
						view.select_map_mode(active);
						view.pin_anchor(at, {view.width * .5f, view.height * .5f});
						view.draw();
						const auto pt = view.screen(at.x, at.y);
						std::array<uint8_t, 4> pixel{};
						glReadPixels(pt.x, view.dock() + view.height - 1 - pt.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
						// EU4's bar modes are lit like political, so only their palette entry is compared.
						if(view.lit_mode() && view.pick(pt.x, pt.y) == compact &&
							data.catalog.palettes[unsigned(active) - 2].at(compact) == expected) return;
						if(view.pick(pt.x, pt.y) != compact || rgb(pixel[0], pixel[1], pixel[2]) != expected)
							throw std::runtime_error("Diagnostic map data disagrees for mode " + std::to_string(unsigned(active)) +
								" at source province " + std::to_string(original));
					};
					const auto paris_anchor = anchor(183);
					for(const auto& [active, color] : {
							std::pair{mode::province_ids, mode_category("183")},
							std::pair{mode::countries, data.colors.at(paris)},
							std::pair{mode::cultures, mode_category("french")},
							std::pair{mode::religions, rgb(204, 204, 0)},
							std::pair{mode::development, rgb(153, 145, 58)},
							std::pair{mode::administrative, rgb(125, 124, 72)},
							std::pair{mode::diplomatic, rgb(125, 124, 72)},
							std::pair{mode::military, rgb(117, 118, 76)},
							std::pair{mode::goods, rgb(230, 219, 181)},
							std::pair{mode::areas, mode_category("ile_de_france_area")},
							std::pair{mode::regions, mode_category("france_region")},
							std::pair{mode::superregions, mode_category("europe_superregion")},
							std::pair{mode::continents, mode_category("europe")},
							std::pair{mode::terrain_types, rgb(179, 255, 64)},
							std::pair{mode::winter, winter_colors[1]}})
						sample_mode(active, 183, paris_anchor, color);
					sample_mode(mode::areas, 177, anchor(177), rgb(231, 143, 5));
					sample_mode(mode::impassable, 1801, anchor(1801), rgb(172, 89, 56));
					sample_mode(mode::climate, 1797, anchor(1797), climate_colors[1]);
					sample_mode(mode::climate, 2429, anchor(2429), climate_colors[3]);
					sample_mode(mode::winter, 2429, anchor(2429), winter_colors[3]);
					sample_mode(mode::monsoon, 585, anchor(585), monsoon_colors[1]);
					const auto prior_water_style = view.water;
					view.water.color = glm::vec3(.95f, .1f, .45f);
					const auto holland = anchor(1269);
					sample_mode(mode::province_ids, 1269, holland, mode_category("1269"));
					sample_mode(mode::areas, 1269, holland, mode_category("north_sea_area"));
					sample_mode(mode::regions, 1269, holland, mode_category("north_atlantic_region"));
					sample_mode(mode::superregions, 1269, holland, mode_category("north_european_sea_superregion"));
					sample_mode(mode::trade, 1269, holland, ocean); // EU4 case 4: seas keep the sea colour
					sample_mode(mode::climate, 1269, holland, ocean);
					view.water = prior_water_style;
				}
				view.select_map_mode(preview_map_mode::political);
				view.fit();

				if(view.camera_settings.minimum_height != 50.f || view.camera_settings.rotate_height != 800.f ||
						view.camera_settings.maximum_height != 3000.f)
					throw std::runtime_error("Vanilla camera profile did not resolve from defines.lua");
				view.selected = 0;
				view.light_terrain = false;
				view.animate_water = false;
				view.outlines = false;
				view.show_rivers = false;
				view.markers = false;
				SendMessageW(view.hwnd, WM_KEYDOWN, 'P', 0);
				if(!view.perspective_view) throw std::runtime_error("Perspective camera toggle did not activate");
				for(float level : {3.f, 12.f, 26.f, preview_camera::closest_zoom}) {
					state.map_state.zoom = level;
					view.pin_anchor(ridge, {view.width * .5f, view.height * .5f});
					const auto pose = view.camera_pose();
					const auto origin = glm::dvec3(glm::dvec2(state.map_state.pos) * glm::dvec2(pose.size), 0.);
					const auto world = glm::vec3(view.map_displacement(ridge, pose),
						view.terrain_amount() * view.relief.at(ridge.x, ridge.y));
					auto ray = pose.screen_ray(pose.screen(world));
					ray.origin += origin;
					const auto recovered = view.relief.intersect(ray, pose.size, view.terrain_amount(), pose.near_plane, pose.far_plane);
					if(!recovered || glm::length((*recovered - ridge) * pose.size) > .015f ||
							(level == 3.f ? pose.sine != 0.f : pose.sine <= 0.f))
						throw std::runtime_error("Perspective terrain ray failed to round trip the Alpine anchor");
					view.draw();
					view.check(ridge.x, ridge.y, wallis);
				}
				const glm::ivec2 cursor(view.width / 2 + 38, view.height / 2 + 24);
				const auto anchor_before = view.map_under_cursor(cursor.x, cursor.y);
				view.zoom(.76f, cursor.x, cursor.y);
				const auto anchor_after = view.map_under_cursor(cursor.x, cursor.y);
				if(!anchor_before || !anchor_after || glm::length((*anchor_before - *anchor_after) * view.camera_pose().size) > .025f)
					throw std::runtime_error("Perspective wheel zoom lost its terrain anchor");

				SendMessageW(view.hwnd, WM_MBUTTONDOWN, 0, MAKELPARAM(cursor.x, cursor.y));
				const glm::ivec2 dragged = cursor + glm::ivec2(31, -22);
				SendMessageW(view.hwnd, WM_MOUSEMOVE, MK_MBUTTON, MAKELPARAM(dragged.x, dragged.y));
				SendMessageW(view.hwnd, WM_MBUTTONUP, 0, MAKELPARAM(dragged.x, dragged.y));
				const auto anchor_dragged = view.map_under_cursor(dragged.x, dragged.y);
				if(!anchor_dragged || glm::length((*anchor_after - *anchor_dragged) * view.camera_pose().size) > .025f)
					throw std::runtime_error("Perspective drag lost its terrain anchor");

				view.toggle_fullscreen();
				view.pin_anchor(ridge, {view.width * .5f, view.height * .5f});
				view.draw();
				view.check(ridge.x, ridge.y, wallis);
				view.toggle_fullscreen();
				view.pin_anchor(ridge, {view.width * .5f, view.height * .5f});
				view.draw();
				view.check(ridge.x, ridge.y, wallis);

				state.map_state.pos = {.999f, .48f};
				state.map_state.zoom = preview_camera::closest_zoom;
				const glm::vec2 seam_anchor{.0009f, .48f};
				const auto& bitmap = state.map_state.map_data;
				const auto indexed = bitmap.province_id_map[size_t(seam_anchor.y * bitmap.size_y) * bitmap.size_x +
					unsigned(seam_anchor.x * bitmap.size_x)];
				view.draw();
				view.check(seam_anchor.x, seam_anchor.y, indexed);

				view.captions = true;
				view.country = 0;
				const auto solon = std::ranges::find_if(data.catalog.countries, [](auto const& entry) { return entry.tag == "SOL"; });
				if(solon == data.catalog.countries.end() || solon->owned >= 22 || !solon->has_label_anchor)
					throw std::runtime_error("Installed low-province-count label fixture is missing");
				const auto label_projection = std::exchange(view.perspective_view, false);
				state.map_state.zoom = 1.45f;
				state.map_state.pos = solon->label_anchor;
				view.draw();
				const auto solon_index = unsigned(solon - data.catalog.countries.begin());
				if(std::ranges::none_of(view.labels.records(), [=](auto const& item) { return item.country == solon_index; }))
					throw std::runtime_error("Overview suppressed Solon despite its visible land area");
				view.perspective_view = label_projection;
				// Names keep EU4's minimum map size (a 6.5-texel line). Byzantium's and Mainz's 1444 lands, split into small
				// pieces, hold no fit at that size and are not listed; Hesse covers the two-province case.
				for(const std::string_view tag : {"POR", "ENG", "SCO", "FRA", "CAS", "ARA", "BUR", "HAB", "POL",
						"LIT", "NOR", "SWE", "HUN", "TUR", "MOS", "MNG", "HES"}) {
					const auto nation = std::ranges::find_if(data.catalog.countries, [&](auto const& item) { return item.tag == tag; });
					if(nation == data.catalog.countries.end()) throw std::runtime_error("Missing label registry tag");
					const auto index = unsigned(nation - data.catalog.countries.begin());
					bool found = false;
					for(float level : {3.6f, 5.8f, 9.f, 14.f, 19.f}) {
						state.map_state.zoom = level;
						state.map_state.pos = nation->has_label_anchor ? nation->label_anchor : nation->position;
						view.draw();
						const auto captions = view.labels.records();
						const auto word = std::ranges::find_if(captions, [&](auto const& item) { return item.country == index; });
						if(word == captions.end()) continue;
						const auto glyph_shapes = view.labels.glyph_ink();
						const auto pose = view.camera_pose();
						const auto own_glyphs = glyph_shapes.subspan(word->first, word->last - word->first);
						if(own_glyphs.empty()) throw std::runtime_error("Label emitted no ink");
						// Names keep their map size, so a small country's name is legible only closer in.
						if(word->line_pixels < 10.f) continue;
						// As in EU4, a name may cross a lake or overhang its border slightly: each glyph's centre must be on
						// the country's land, and at most the layout's allowance of its nine samples may fall outside.
						for(const auto& glyph : own_glyphs) {
							unsigned outside = 0;
							for(float u : {0.f, .5f, 1.f}) for(float v : {0.f, .5f, 1.f}) {
								// The layout samples map texels; screen picks round to whole pixels, so one pixel of tolerance.
								const auto at = glyph.at(u, v);
								// Water does not count against a name, as in the layout.
								const auto owned_at = [&](int x, int y) {
									const auto id = view.pick(x, y, pose);
									if(id && id >= first_water) return true;
									return id && id < first_water && data.catalog.owners.at(id) == index &&
										(data.catalog.political_colors.at(id) >> 24);
								};
								const int x = int(at.x), y = int(at.y);
								const auto province = view.pick(x, y, pose);
								const bool owned = owned_at(x, y) || owned_at(x + 1, y) || owned_at(x - 1, y) ||
									owned_at(x, y + 1) || owned_at(x, y - 1);
								if(!owned && ((u == .5f && v == .5f) || ++outside > 9u - preview_map_label_limits.owned_samples))
									throw std::runtime_error("Label ink left the owning country: " + std::string(tag) + " zoom " +
										std::to_string(level) + " sample " + std::to_string(u) + "," + std::to_string(v) + " at " +
										std::to_string(int(at.x)) + "," + std::to_string(int(at.y)) + " province " + std::to_string(province));
							}
						}
						for(const auto& other : captions) if(other.country != index)
							for(const auto& glyph : own_glyphs)
								for(const auto& their_glyph : glyph_shapes.subspan(other.first, other.last - other.first))
									if(label_ink_overlap(glyph, their_glyph)) throw std::runtime_error("Rendered country labels overlap");
						++label_cases;
						curved_cases += word->turn_degrees > 5.f;
						found = true;
						break;
					}
					if(!found) throw std::runtime_error("Country label did not fit any tested zoom: " + std::string(tag));
				}
				if(curved_cases < 3) throw std::runtime_error("Too few installed country labels followed curved paths");
				view.captions = false;
				if(!data.catalog.seasons.loaded || !view.winter_field || !view.snow_noise || view.lighting.season_equator_y != 671.f ||
						!view.map_layers[0] || !view.seasonal_palettes[0] || !view.seasonal_palettes[1] || !view.seasonal_palettes[3] ||
						data.catalog.seasons.balance[0][0] != glm::vec3(.8f, .8f, 1.1f))
					throw std::runtime_error("Installed seasonal textures or lighting settings are missing");
				const auto saved_date = state.current_date;
				const auto previous_mix = view.terrain_mix;
				const bool previous_light = view.light_terrain, previous_foliage = view.show_vegetation;
				view.light_terrain = true;
				view.show_vegetation = false;
				view.terrain_mix = 1.f;
				state.map_state.zoom = 28.f;
				const auto patch = [&](sys::year_month_day day, bool snow, bool light) {
					state.current_date = sys::date(day, state.start_date);
					view.show_snow = snow;
					view.show_season_light = light;
					view.draw();
					std::array<uint8_t, 4 * 32 * 32> sample{};
					glReadPixels(view.width / 2 - 16, view.dock() + view.height / 2 - 16,
						32, 32, GL_RGBA, GL_UNSIGNED_BYTE, sample.data());
					return sample;
				};
				const auto sample_site = [&](glm::vec2 anchor, unsigned original, uint8_t zone) {
					view.pin_anchor(anchor, {view.width * .5f, view.height * .5f});
					const auto id = view.pick(view.width / 2, view.height / 2);
					if(id != imported->source_to_map.at(original) || data.catalog.winter_zones.at(id) != zone)
						throw std::runtime_error("Seasonal framebuffer anchor picked unexpected geography");
				};
				constexpr sys::year_month_day january{1445, 1, 15}, july{1445, 7, 15};
				sample_site({.72f, .16f}, 2429, 3);
				const auto cold_winter = patch(january, false, false);
				const auto cold_snow = patch(january, true, false);
				const auto cold_light = patch(january, false, true);
				const auto cold_summer = patch(july, false, false);
				size_t snow_pixels = 0;
				for(size_t i = 0; i < cold_snow.size(); i += 4)
					snow_pixels += int(cold_snow[i]) + cold_snow[i + 1] + cold_snow[i + 2] >
						int(cold_winter[i]) + cold_winter[i + 1] + cold_winter[i + 2] + 12;
				if(snow_pixels < 128 || cold_winter == cold_summer || cold_light == cold_winter ||
						cold_summer != patch(july, true, false))
					throw std::runtime_error("Installed seasonal material response failed at Agan: " + std::to_string(snow_pixels));
				sample_site({.534f, .675f}, 1797, 0);
				if(patch(january, true, false) != patch(january, false, false))
					throw std::runtime_error("Winter snow leaked into the Inner Kongo control");
				state.current_date = saved_date;
				view.terrain_mix = previous_mix;
				view.light_terrain = previous_light;
				view.show_vegetation = previous_foliage;
				view.show_snow = view.show_season_light = true;

				const bool prior_sites = view.sites;
				view.sites = false;
				view.terrain_mix = 1.f;
				state.map_state.zoom = 43.f;
				const auto verify_decoration = [&](std::wstring_view mesh, unsigned original, glm::vec3 location, float scale, float yaw) {
					const auto it = std::ranges::find_if(data.catalog.ground_objects, [&](auto const& object) {
						return object.original_id == original && data.catalog.models.at(object.model).path.filename() == mesh;
					});
					const glm::vec2 anchor{location.x / sdk.map.width, 1.f - location.z / sdk.map.height};
					if(it == data.catalog.ground_objects.end() || glm::distance(it->position, anchor) > .000001f ||
							it->scale != scale || it->lift != location.y || std::abs(it->yaw - yaw) > .00001f)
						throw std::runtime_error("Stock ambient asset position, scale or yaw did not resolve for province " + std::to_string(original));
					view.pin_anchor(it->position, {view.width * .5f, view.height * .5f});
					const auto frame = [&](bool visible) {
						view.show_ground_objects = visible;
						view.draw();
						std::array<uint8_t, 88 * 88 * 4> pixels{};
						glReadPixels(view.width / 2 - 44, view.dock() + view.height / 2 - 44,
							88, 88, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
						return pixels;
					};
					const auto plain = frame(false);
					const auto drawn = frame(true);
					if(!view.models.ready(it->model))
						throw std::runtime_error("Installed landmark failed to upload: " + view.models.error(it->model));
					if(!view.models.ground_object_count() || plain == drawn ||
							view.pick(view.width / 2, view.height / 2) != imported->source_to_map.at(original))
						throw std::runtime_error("Decoration framebuffer or raster picking failed");
				};
				verify_decoration(L"pyramids.mesh", 361, {3288.8f, .1f, 1142.f}, .6f, 0.f);
				verify_decoration(L"desert_skeleton.mesh", 1801, {3150.f, .1f, 270.f}, .4f, .8726646f);
				view.terrain_mix = previous_mix;
				view.sites = prior_sites;

				// Freeze the camera and compare the same raised scene under each observer.
				view.pin_anchor(french.position, {view.width * .5f, view.height * .5f});
				const bool previous_captions = view.captions;
				view.captions = true;
				const auto sample_visibility = [&] {
					view.draw();
					std::array<uint8_t, 24 * 24 * 4> pixels{};
					glReadPixels(view.width / 2 - 12, view.dock() + view.height / 2 - 12,
						24, 24, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
					return pixels;
				};
				std::vector<preview_visibility> local_visibility(data.colors.size());
				view.set_visual_time(std::chrono::seconds(2));
				const auto local_visible = sample_visibility();
				const auto first_label_generation = view.labels.layout_generation();
				local_visibility[paris] = preview_visibility::unobserved;
				view.set_visibility(1, local_visibility);
				const auto local_fog = sample_visibility();
				const auto fog_label_generation = view.labels.layout_generation();
				if(fog_label_generation <= first_label_generation)
					throw std::runtime_error("Visibility failed to invalidate country-label placement");
				view.set_visual_time(std::chrono::seconds(16));
				const auto shifted_fog = sample_visibility();
				if(view.labels.layout_generation() != fog_label_generation)
					throw std::runtime_error("Fog animation rebuilt the cached country labels");
				local_visibility[paris] = preview_visibility::unexplored;
				view.set_visibility(2, local_visibility, std::chrono::seconds(1));
				const auto local_unknown = sample_visibility();
				view.set_visual_time(std::chrono::seconds(40));
				const auto stable_unknown = sample_visibility();
				if(local_visible == local_fog || local_fog == shifted_fog || local_unknown == local_fog ||
						local_unknown != stable_unknown || view.pick(view.width / 2, view.height / 2) != paris)
					throw std::runtime_error("Installed fog texture, terra incognita, or raised picking failed");
				view.set_visual_time(std::chrono::seconds(2));
				local_visibility[paris] = preview_visibility::visible;
				local_visibility[imported->source_to_map.at(1801)] = preview_visibility::unexplored;
				view.set_visibility(3, local_visibility);
				if(sample_visibility() != local_visible)
					throw std::runtime_error("Active visibility pass modified a visible raised province");
				// Above NGraphics.DRAW_DETAILED_CUTOFF the fog of war fades out with the province names (vFoWOpacity_Time.x).
				{
					view.captions = false;
					state.map_state.zoom = 3.3f;
					view.pin_anchor(french.position, {view.width * .5f, view.height * .5f});
					view.draw();
					for(int step = 0; step < 2; ++step) view.advance_visuals(std::chrono::milliseconds(500));
					local_visibility[paris] = preview_visibility::visible;
					local_visibility[imported->source_to_map.at(1801)] = preview_visibility::visible;
					view.set_visibility(4, local_visibility);
					const auto far_visible = sample_visibility();
					local_visibility[paris] = preview_visibility::unobserved;
					view.set_visibility(5, local_visibility);
					if(sample_visibility() != far_visible || view.fog_fade != 0.f)
						throw std::runtime_error("Fog of war did not fade out above the detailed-map cutoff");
					state.map_state.zoom = 43.f;
					view.pin_anchor(french.position, {view.width * .5f, view.height * .5f});
					view.draw();
					for(int step = 0; step < 2; ++step) view.advance_visuals(std::chrono::milliseconds(500));
					if(sample_visibility() == far_visible || view.fog_fade != 1.f)
						throw std::runtime_error("Fog of war did not return below the detailed-map cutoff");
				}
				view.set_visibility(0, {});
				view.set_visual_time({});
				view.captions = previous_captions;
				view.fit();
			}
#endif

			if(data.synthetic) verify_synthetic_ownership(view);
#ifdef MERCATOR_EU4_PREVIEW
			if(eu4) verify_vanilla_ownership(view, *imported, output);
#endif
			const auto begin_frames = std::chrono::steady_clock::now();
			for(int i = 0; i < 60; ++i) { view.draw(); glFinish(); }
			PROCESS_MEMORY_COUNTERS memory{};
			K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
			std::ofstream out(report);
			out << (eu4 ? "passed=dimensions,orientation,political_colors,sea,original_ids,five_capitals,country_selector,flags,mouse_zoom,mouse_pan,wrap,resize,dpi,fullscreen,capital_overlay,terrain_transition,water_tint,country_labels,calendar,preview_save,city_port_fort,development_sprite,installed_building_meshes,country_profile,tooltips,installed_military_rigs,installed_foliage,nine_forest_regions,tree_tint,tree_geographic_tint,tree_season,tree_lod,unpainted_canopy,heightmap_picking,grid_inversion,terrain_atlas,major_river_presence,seine_framebuffer,water_animation,cursor_relief_zoom,historical_map_modes,authored_map_colors,development_components,overlapping_climates,diagnostic_sea_memberships,installed_map_font_mips,political_terrain_material,unpainted_terrain,historical_occupation_mask,installed_international_border,coastline_and_lake_picking,overview_sea_borders,polar_border_clipping,raised_polar_border_clipping,tilted_polar_border_clipping,international_date_line_picking,perspective_terrain_rays,perspective_zoom_drag,perspective_fullscreen,perspective_wrap,territorial_country_labels,low_province_count_label,seasonal_colormaps,regional_season_light,winter_climate_snow,ground_landmark_transforms,ground_landmark_framebuffers,installed_fog_animation,fog_detailed_cutoff,stable_terra_incognita,raised_visibility_picking,incremental_troyes_ownership,ownership_color_update,ownership_label_invalidation\n" :
				"passed=dimensions,orientation,colors,pan,zoom,picking,border_compositing,curved_border_join,subpixel_crossing_geometry,province_outline,country_outline,label_components,wrapped_label_path,map_font_mip_filter,visibility,discovery_transition,observer_switch,calendar,save_roundtrip,foliage_tiles,foliage_lod,scene_lighting,srgb_transfer,season_timeline,winter_field,incremental_ownership\n")
				<< "map=" << state.map_state.map_data.size_x << "x" << state.map_state.map_data.size_y
				<< " provinces=" << state.world.province_size() << " nations=" << state.world.nation_size()
				<< "\nms_world_import=" << std::chrono::duration<double, std::milli>(world_ready - began).count() << '\n'
				<< "opengl=" << glGetString(GL_VERSION) << "\nrenderer=" << glGetString(GL_RENDERER)
				<< "\nms_to_ready=" << std::chrono::duration<double, std::milli>(ready - began).count()
				<< "\nmean_frame_ms_glfinish=" << std::chrono::duration<double, std::milli>(
					std::chrono::steady_clock::now() - begin_frames).count() / 60
				<< "\nworking_set_bytes=" << memory.WorkingSetSize << "\npeak_working_set_bytes=" << memory.PeakWorkingSetSize << '\n';
			if(eu4) out << "historical_occupations=" << data.catalog.occupations
				<< " unresolved_controllers=" << data.catalog.unresolved_controllers << '\n'
				<< "label_cases=" << label_cases << " curved_label_cases=" << curved_cases << '\n'
				<< "sun_east=" << view.lighting.sun.x << " sun_up=" << view.lighting.sun.y << " sun_north=" << view.lighting.sun.z
				<< "\ncolor_attachment=" << preview_color_attachment() << " framebuffer_srgb=" << unsigned(glIsEnabled(GL_FRAMEBUFFER_SRGB)) << '\n';
			const auto error = glGetError();
			out << "gl_error=" << error << '\n';
			return out && error == GL_NO_ERROR ? 0 : 1;
		}
#ifdef MERCATOR_EU4_PREVIEW
		std::optional<preview_water_capture> water_capture;
		if(!water_output.empty()) {
			water_capture.emplace(water_output);
			water_capture->prepare(view, *imported);
		}
#endif
		// MERCATOR_HIDDEN_WINDOW: a test run that renders and captures without putting a window on the desktop.
		int show = GetEnvironmentVariableW(L"MERCATOR_HIDDEN_WINDOW", nullptr, 0) > 1 ? SW_HIDE : SW_SHOWNORMAL;
#ifdef MERCATOR_EU4_PREVIEW
		if(water_capture && GetEnvironmentVariableW(L"MERCATOR_WATER_CAPTURE_HIDDEN", nullptr, 0) > 1)
			show = SW_HIDE;
#endif
		ShowWindow(view.hwnd, show);
		const auto visual_epoch = std::chrono::steady_clock::now();
		auto previous_frame = visual_epoch;
		// MERCATOR_FRAME_PROFILE=<file>: play as MERCATOR_FRAME_PROFILE_TAG (default FRA) at MERCATOR_FRAME_PROFILE_SPEED
		// (default 3) for MERCATOR_FRAME_PROFILE_FRAMES frames (default 600), writing each frame's calendar, visuals, draw
		// and present times (ms) and the date, then exit. For finding where an unpaused game's frame time goes.
		std::ofstream frame_profile;
		int profile_frames = 0;
		int profile_until_day = -1, profile_command_day = -1;
		const auto env_text = [](wchar_t const* name) { wchar_t text[512] = {}; const auto n = GetEnvironmentVariableW(name, text, 512); return n > 0 && n < 512 ? std::wstring(text) : std::wstring(); };
		if(const auto file = env_text(L"MERCATOR_FRAME_PROFILE"); eu4 && !file.empty()) {
			frame_profile.open(std::filesystem::path(file));
			const auto tag_text = env_text(L"MERCATOR_FRAME_PROFILE_TAG");
			const std::string tag = tag_text.empty() ? std::string("FRA") : simple_fs::native_to_utf8(tag_text);
			const auto speed_text = env_text(L"MERCATOR_FRAME_PROFILE_SPEED"), frames_text = env_text(L"MERCATOR_FRAME_PROFILE_FRAMES");
			profile_frames = frames_text.empty() ? 600 : std::max(1, _wtoi(frames_text.c_str()));
			if(const auto found = view.data.catalog.tag_index.find(tag); found != view.data.catalog.tag_index.end()) {
				view.choose_country(found->second);
				view.activate_ui({preview_ui_action::campaign});
			}
			// MERCATOR_FRAME_PROFILE_AFTER_DAYS=<n>: first run n days at full speed without drawing (the late game has no
			// loader), then profile.
			if(const auto after = env_text(L"MERCATOR_FRAME_PROFILE_AFTER_DAYS"); !after.empty()) {
				const auto until = state.current_date.value + _wtoi(after.c_str());
				view.clock.set_speed(preview_clock::max_speed);
				view.clock.pause(false);
				while(state.current_date.value < until && view.clock.running) view.update_calendar(preview_clock::duration::zero());
				frame_profile << "# after_days " << _wtoi(after.c_str()) << " reached_day " << state.current_date.value << '\n';
			}
			if(const auto until = env_text(L"MERCATOR_FRAME_PROFILE_UNTIL_DAY"); !until.empty()) view.sim_stop_day = profile_until_day = _wtoi(until.c_str());
			if(const auto at = env_text(L"MERCATOR_FRAME_PROFILE_COMMAND_DAY"); !at.empty()) view.sim_stop_day = profile_command_day = _wtoi(at.c_str());
			view.clock.set_speed(unsigned(std::clamp(speed_text.empty() ? 3 : _wtoi(speed_text.c_str()), 1, int(preview_clock::max_speed))));
			view.clock.pause(false);
			preview_clock_profile::on = true;
			frame_profile << "frame\tcalendar_ms\tvisuals_ms\tdraw_ms\tpresent_ms\tday\n";
		}
		// The simulation thread (preview::start_sim_worker) for the interactive game; MERCATOR_SIM_THREAD=0 keeps the days
		// on this thread. It is stopped before the view goes, whichever way the loop ends.
		struct sim_worker_guard {
			preview& view;
			~sim_worker_guard() { try { view.stop_sim_worker(); } catch(...) {} }
		} sim_guard{view};
		if(eu4 && env_text(L"MERCATOR_SIM_THREAD") != L"0"
#ifdef MERCATOR_EU4_PREVIEW
				&& !water_capture
#endif
				) view.start_sim_worker();
		if(frame_profile.is_open()) frame_profile << "# sim_thread " << (view.sim_threaded ? 1 : 0) << '\n';
		while(!view.exit) {
			MSG message{};
			while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
				TranslateMessage(&message);
				DispatchMessageW(&message);
			}
			view.update_music();
			const auto now = std::chrono::steady_clock::now();
			const auto ms_since = [](auto from) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); };
			double calendar_ms = 0, visuals_ms = 0;
			if(eu4) {
				const auto delta = std::min(std::chrono::duration_cast<preview_clock::duration>(now - previous_frame),
					preview_clock::duration(std::chrono::milliseconds(250)));
				if(view.sim_threaded) view.sim_sync_frame();
				else view.update_calendar(delta);
				calendar_ms = ms_since(now);
				const auto visuals_began = std::chrono::steady_clock::now();
				view.advance_visuals(delta);
				view.set_visual_time(now - visual_epoch);
				visuals_ms = ms_since(visuals_began);
			}
			previous_frame = now;
			if(frame_profile.is_open()) {
				const auto draw_began = std::chrono::steady_clock::now();
				view.draw();
				glFinish();
				const double draw_ms = ms_since(draw_began);
				const auto present_began = std::chrono::steady_clock::now();
				SwapBuffers(state.win_ptr->opengl_window_dc);
				frame_profile << profile_frames << '\t' << calendar_ms << '\t' << visuals_ms << '\t' << draw_ms << '\t' << ms_since(present_began)
					<< '\t' << state.current_date.value << '\n';
				// MERCATOR_FRAME_PROFILE_COMMAND_DAY=<day>: the clock first stops at that day; a player command (a loan) then
				// runs as a transaction and the clock goes on to MERCATOR_FRAME_PROFILE_UNTIL_DAY, so a run with the simulation
				// thread and one without compare with a command in them.
				if(profile_command_day >= 0 && !view.clock.running && int(state.current_date.value) == profile_command_day) {
					profile_command_day = -1;
					// MERCATOR_FRAME_PROFILE_CAMPAIGN_RESTORE=1: capture the campaign and replace it with the capture first (with
					// the simulation thread running): the end state must equal a run without it.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_CAMPAIGN_RESTORE").empty()) {
						auto capture = view.capture_campaign();
						const auto error = view.replace_campaign(std::move(capture));
						frame_profile << "# campaign_restore " << (error.empty() ? std::string("ok") : error) << " threaded " << (view.sim_threaded ? 1 : 0) << '\n';
					}
					// MERCATOR_FRAME_PROFILE_DECISION=1: also press the decisions page's execute button on the first decision the
					// player can take, as a click sends it.
					// MERCATOR_FRAME_PROFILE_POLICY=1: a test setup (no country has full idea groups in 1444). First the_combination_act
					// through the picker without the groups (refused), then with aristocracy, innovativeness and economic ideas
					// complete: the_combination_act and the_court_of_wards_and_liveries, two administrative policies, so one costs
					// POLICY_COST a month (compare the state dump's administrative power with a run without this hook).
					if(!env_text(L"MERCATOR_FRAME_PROFILE_POLICY").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const unsigned player = unsigned(view.frontend.playing_country());
						auto& k = cat.countries[player];
						const auto find = [&](std::string_view key) { for(size_t q = 0; q < cat.policies.size(); ++q) if(cat.policies[q].key == key) return q + 1; return size_t(0); };
						const size_t combination = find("the_combination_act"), wards = find("the_court_of_wards_and_liveries");
						view.activate_ui({preview_ui_action::policy_slot, 1});
						const auto refused = preview_policy_refusal(cat, player, combination - 1, view.frontend.event_year);
						view.activate_ui({preview_ui_action::policy_choose, unsigned(combination)});
						frame_profile << "# policy refused " << refused << " active " << k.active_policies.size() << '\n';
						k.idea_choices.clear();
						for(size_t g = 0; g < cat.idea_groups.size(); ++g)
							if(cat.idea_groups[g].key == "aristocracy_ideas" || cat.idea_groups[g].key == "innovativeness_ideas" || cat.idea_groups[g].key == "economic_ideas")
								k.idea_choices.push_back({uint16_t(g), uint8_t(cat.idea_groups[g].idea_modifiers.size())});
						const double before = preview_country_modifier(k, "production_efficiency");
						view.activate_ui({preview_ui_action::policy_choose, unsigned(combination)});
						view.activate_ui({preview_ui_action::policy_slot, 2});
						view.activate_ui({preview_ui_action::policy_choose, unsigned(wards)});
						frame_profile << "# policy loaded " << cat.policies.size() << " picker " << view.frontend.policy_select_category << " active " << k.active_policies.size()
							<< " production_efficiency " << before << "->" << preview_country_modifier(k, "production_efficiency") << " adm_cost " << preview_policy_cost(cat.defines, k, 0)
							<< " adm " << k.military.power[0] << " gain " << preview_monthly_power(cat.defines, k, 0) << " repeal_day " << preview_policy_repeal_day(cat, k, combination - 1)
							<< " today " << cat.today << '\n';
						view.activate_ui({preview_ui_action::policy_slot, 1}); // the lock: no repeal
						frame_profile << "# policy after repeal click active " << k.active_policies.size() << '\n';
					});
					// MERCATOR_FRAME_PROFILE_ARMY=1: select the player's first army, press next, go to and disband, as clicks do.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_ARMY").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const unsigned player = unsigned(view.frontend.playing_country());
						int first = -1, armies = 0;
						for(size_t i = 0; i < cat.armies.size(); ++i)
							if(cat.armies[i].owner == player && !cat.armies[i].navy && !cat.armies[i].units.empty()) { if(first < 0) first = int(i); ++armies; }
						frame_profile << "# army armies " << armies << " first " << first;
						if(first < 0) { frame_profile << '\n'; return; }
						view.selected_army = first; view.selected_armies = {first}; view.frontend.selected_army = first; view.frontend.selected_count = 1;
						view.activate_ui({preview_ui_action::army_next});
						const int after_next = view.selected_army;
						const auto camera = view.state.map_state.pos;
						const auto regiments = cat.armies[size_t(after_next)].units.size();
						const double manpower = cat.countries[player].military.manpower;
						const auto refusal = preview_disband_refusal(cat, size_t(after_next));
						view.activate_ui({preview_ui_action::army_disband});
						frame_profile << " next " << after_next << " camera " << camera.x << ',' << camera.y << " regiments " << regiments
							<< " refusal '" << refusal << "' after_disband " << cat.armies[size_t(after_next)].units.size()
							<< " manpower " << manpower << "->" << cat.countries[player].military.manpower << " selected " << view.selected_army << '\n';
					});
					// MERCATOR_FRAME_PROFILE_SPLIT=1: select the player's largest army and press split in half, as a click does.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_SPLIT").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const unsigned player = unsigned(view.frontend.playing_country());
						int pick = -1;
						for(size_t i = 0; i < cat.armies.size(); ++i)
							if(cat.armies[i].owner == player && !cat.armies[i].navy && (pick < 0 || cat.armies[i].units.size() > cat.armies[size_t(pick)].units.size())) pick = int(i);
						if(pick < 0) { frame_profile << "# split no army\n"; return; }
						const auto kinds = [&](preview_army const& a) {
							std::map<std::string, int> n;
							for(auto const& r : a.units) ++n[cat.unit_types[r.type].kind];
							std::string out;
							for(auto const& [k, c] : n) out += k + "=" + std::to_string(c) + " ";
							return out;
						};
						const auto before = kinds(cat.armies[size_t(pick)]);
						view.selected_army = pick; view.selected_armies = {pick}; view.frontend.selected_army = pick; view.frontend.selected_count = 1;
						view.activate_ui({preview_ui_action::army_split});
						auto const& o = cat.armies[size_t(pick)];
						frame_profile << "# split army " << pick << " before " << before << "| kept " << kinds(o) << "general '" << simple_fs::native_to_utf8(o.general)
							<< "' | selected " << view.selected_army;
						if(view.selected_army != pick) {
							auto const& h = cat.armies[size_t(view.selected_army)];
							frame_profile << " new " << kinds(h) << "name '" << simple_fs::native_to_utf8(h.name) << "' at " << h.location << " (from " << o.location << ")";
						}
						frame_profile << '\n';
					});
					// MERCATOR_FRAME_PROFILE_DETACH_SIEGE=1: on each live siege, the besieger's largest army there detaches for siege
					// (preview_detach_siege, the function the troop panel button calls; the player has no siege this early).
					if(!env_text(L"MERCATOR_FRAME_PROFILE_DETACH_SIEGE").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const auto kinds = [&](preview_army const& a) {
							std::map<std::string, int> n;
							for(auto const& r : a.units) ++n[cat.unit_types[r.type].kind];
							std::string out;
							for(auto const& [k, c] : n) out += k + "=" + std::to_string(c) + " ";
							return out;
						};
						const auto sieges = cat.sieges;
						for(auto const& sg : sieges) {
							int pick = -1;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == sg.besieger && !cat.armies[i].navy && cat.armies[i].location == sg.province &&
										(pick < 0 || cat.armies[i].units.size() > cat.armies[size_t(pick)].units.size())) pick = int(i);
							if(pick < 0) continue;
							const auto before = kinds(cat.armies[size_t(pick)]);
							const auto refusal = preview_detach_siege_refusal(cat, size_t(pick));
							const auto part = preview_detach_siege(cat, size_t(pick));
							frame_profile << "# detach_siege " << cat.countries[sg.besieger].tag << " province " << sg.province << " fort "
								<< cat.province_profiles[sg.province].fort_level << " need " << preview_siege_force_thousands(cat, cat.sim_rules, sg.province)
								<< "k before " << before << "| refusal '" << refusal << "'";
							if(part != SIZE_MAX) frame_profile << " detached " << kinds(cat.armies[part]) << "| kept " << kinds(cat.armies[size_t(pick)]);
							frame_profile << '\n';
						}
					});
					// MERCATOR_FRAME_PROFILE_ANNEX=1: every diplomatic annexation in progress, with its start day and progress.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_ANNEX").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						for(auto const& k : cat.countries)
							if(k.annexing) frame_profile << "# annex " << k.tag << " -> " << cat.countries[k.annexing].tag << " started " << k.annex_started
								<< " progress " << k.annex_progress << " today " << cat.today << '\n';
					});
					// MERCATOR_FRAME_PROFILE_LEADER_UPKEEP=1: every country paying leader upkeep (preview_leader_upkeep), with its
					// land and naval leader counts and pools.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_LEADER_UPKEEP").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						size_t paying = 0;
						for(size_t id = 1; id < cat.countries.size(); ++id) {
							if(!cat.countries[id].owned) continue;
							const double mil = preview_leader_upkeep(cat, id, 2), dip = preview_leader_upkeep(cat, id, 1);
							if(mil <= 0 && dip <= 0 && id != cat.player) continue;
							++paying;
							frame_profile << "# upkeep " << cat.countries[id].tag << " land " << preview_leader_count(cat, id, false) << '/' << preview_leader_pool(cat, id, false)
								<< " navy " << preview_leader_count(cat, id, true) << '/' << preview_leader_pool(cat, id, true) << " mil " << mil << " dip " << dip
								<< " flimit " << cat.countries[id].economy.land_force_limit << '/' << cat.countries[id].economy.naval_force_limit << '\n';
						}
						frame_profile << "# upkeep paying " << paying << '\n';
					});
					// MERCATOR_FRAME_PROFILE_RELIGION_SEND=1: the religion view is opened and drawn, and the first province row whose
					// SEND button is enabled is clicked (religion_send); the missionaries before and after are printed.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_RELIGION_SEND").empty()) {
						view.frontend.open_management(preview_management_page::religion);
						view.draw();
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t rows = 0, pick = SIZE_MAX;
							for(; view.frontend.owned_row_province(rows); ++rows)
								if(pick == SIZE_MAX && preview_can_send_missionary(cat, player, view.frontend.owned_row_province(rows))) pick = rows;
							const size_t before = cat.missionaries.size();
							frame_profile << "# religion_send rows " << rows << " pick " << (pick == SIZE_MAX ? -1 : int(pick));
							if(pick != SIZE_MAX) {
								const auto province = view.frontend.owned_row_province(pick);
								view.activate_ui({preview_ui_action::religion_send, unsigned(pick)});
								frame_profile << " province " << province << " " << simple_fs::native_to_utf8(cat.province_name(province)) << " missionaries " << before << " -> " << cat.missionaries.size()
									<< " at_work " << preview_missionary_at(cat, province);
							}
							frame_profile << '\n';
						});
					}
					// MERCATOR_FRAME_PROFILE_DEBASE=1: the economy view's debase currency and declare bankruptcy buttons; prints
					// the charges, treasury and corruption around a debase, then the bankruptcy refusal, a loan, and after.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_DEBASE").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							auto& c = cat.countries[player];
							frame_profile << "# debase charges " << preview_debase_charges(cat, c) << " most " << preview_debase_most(cat, c) << " amount " << preview_debase_amount(cat, player)
								<< " treasury " << c.military.treasury << " corruption " << c.corruption;
							view.activate_ui({preview_ui_action::debase_currency, 0});
							frame_profile << " -> treasury " << c.military.treasury << " corruption " << c.corruption << " charges " << preview_debase_charges(cat, c) << "\n";
							frame_profile << "# bankrupt check '" << preview_bankruptcy_check(cat, player) << "'";
							preview_take_loan(cat, player);
							frame_profile << " loan -> '" << preview_bankruptcy_check(cat, player) << "'";
							view.activate_ui({preview_ui_action::go_bankrupt, 0});
							frame_profile << " -> loans " << c.military.loans.size() << " power " << c.military.power[0] << " bankruptcy " << preview_has_country_modifier(c, "bankruptcy")
								<< " then '" << preview_bankruptcy_check(cat, player) << "'\n";
						});
					}
					// MERCATOR_FRAME_PROFILE_WAR_TAXES=1: the economy view's war taxes button (war_taxes); prints the cost,
					// whether the player is at war, the land maintenance modifier and the military power before and after.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_WAR_TAXES").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							auto const& c = cat.countries[player];
							const auto land = [&] { const auto f = c.start_modifiers.find("land_maintenance_modifier"); return f == c.start_modifiers.end() ? 0.0 : f->second; };
							frame_profile << "# war_taxes cost " << preview_war_taxes_cost(cat, c) << " at_war " << preview_country_at_war(cat, player)
								<< " land_maint " << land() << " mil " << c.military.power[2];
							view.activate_ui({preview_ui_action::war_taxes, 0});
							frame_profile << " -> raised " << c.war_taxes << " modifier " << preview_has_country_modifier(c, "war_taxes");
							// Then at war (a declaration on the player's first neighbour-free target: the next owned country).
							if(!preview_country_at_war(cat, player))
								for(unsigned t = 1; t < cat.countries.size(); ++t)
									if(t != player && cat.countries[t].owned) { preview_declare_war(cat, player, t); break; }
							preview_sync_war_taxes_modifier(cat, player);
							frame_profile << " | at_war " << preview_country_at_war(cat, player) << " raised " << c.war_taxes << " modifier " << preview_has_country_modifier(c, "war_taxes") << " land_maint " << land()
								<< " upkeep " << preview_war_taxes_upkeep(cat, player, 2) << "\n";
						});
					}
					// MERCATOR_FRAME_PROFILE_MONARCH_GENERAL=1: the military view's make-ruler and make-heir general buttons
					// (monarch_general 1 and 2); prints each refusal before, the new roster entry and the refusal after.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_MONARCH_GENERAL").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							auto const& c = cat.countries[player];
							for(const unsigned arg : {1u, 2u}) {
								const bool heir = arg == 2;
								frame_profile << "# monarch_general " << (heir ? "heir " : "ruler ") << simple_fs::native_to_utf8(heir ? c.heir : c.ruler)
									<< " mil " << (heir ? c.heir_skills[2] : c.ruler_skills[2]) << " tradition " << c.military.army_tradition
									<< " power " << preview_monarch_general_power(c, heir) << " refusal '" << preview_monarch_general_refusal(cat, player, heir) << "'";
								const auto before = cat.management[player].roster.size();
								view.activate_ui({preview_ui_action::monarch_general, arg});
								if(cat.management[player].roster.size() > before) {
									auto const& r = cat.management[player].roster.back();
									frame_profile << " -> " << simple_fs::native_to_utf8(r.name) << " pips " << r.pips[0] << r.pips[1] << r.pips[2] << r.pips[3] << " person " << int(r.person);
								}
								frame_profile << " after '" << preview_monarch_general_refusal(cat, player, heir) << "'\n";
							}
						});
					}
					// MERCATOR_FRAME_PROFILE_DETACH_DAMAGED=1: two regiments of the player's largest army lose men, then the card's
					// detach damaged (army_detach_damaged); prints the tooltip state and both units after.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_DETACH_DAMAGED").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && cat.armies[i].units.size() >= 3 &&
										(pick == SIZE_MAX || cat.armies[i].units.size() > cat.armies[pick].units.size())) pick = i;
							if(pick == SIZE_MAX) { frame_profile << "# detach_damaged no army\n"; return; }
							view.selected_army = int(pick); view.selected_armies.assign(1, int(pick)); view.frontend.selected_army = int(pick); view.frontend.selected_count = 1;
							frame_profile << "# detach_damaged before '" << preview_detach_damaged_refusal(cat, pick) << "'";
							cat.armies[pick].units[0].strength = .5f;
							cat.armies[pick].units[2].strength = .75f;
							frame_profile << " after damage '" << preview_detach_damaged_refusal(cat, pick) << "'";
							const size_t before = cat.armies[pick].units.size();
							view.activate_ui({preview_ui_action::army_detach_damaged});
							frame_profile << " regiments " << before << " -> " << cat.armies[pick].units.size() << " + " << cat.armies[size_t(view.selected_army)].units.size()
								<< " selected " << view.selected_army << '\n';
						});
					}
					// MERCATOR_FRAME_PROFILE_MERGE=1: the player's largest idle army is split (army_split), both halves are
					// selected, and the selection bar's merge (army_merge) joins them again; prints the tooltip and the result.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_MERGE").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && cat.armies[i].path.empty() && cat.armies[i].units.size() >= 2 &&
										(pick == SIZE_MAX || cat.armies[i].units.size() > cat.armies[pick].units.size())) pick = i;
							if(pick == SIZE_MAX) { frame_profile << "# merge no army\n"; return; }
							const size_t before = cat.armies[pick].units.size();
							view.selected_army = int(pick); view.selected_armies.assign(1, int(pick)); view.frontend.selected_army = int(pick); view.frontend.selected_count = 1;
							view.activate_ui({preview_ui_action::army_split});
							const int half = view.selected_army;
							view.selected_armies = {half, int(pick)}; view.frontend.selected_count = 2; view.frontend.selected_list = view.selected_armies;
							frame_profile << "# merge split " << pick << " (" << before << ") -> " << cat.armies[pick].units.size() << " + " << cat.armies[size_t(half)].units.size()
								<< " refusal '" << preview_merge_refusal(cat, view.selected_armies) << "'\n";
							view.activate_ui({preview_ui_action::army_merge});
							frame_profile << "# merge kept " << view.selected_army << " regiments " << cat.armies[size_t(view.selected_army)].units.size() << " other " << cat.armies[size_t(half) == size_t(view.selected_army) ? pick : size_t(half)].units.size() << '\n';
						});
					}
					// MERCATOR_FRAME_PROFILE_ATTACH=1: the player's largest idle army is split in half (army_split), the new half
					// clicks Attach (army_attach), the other half is ordered to the farthest own province within 4 steps; a copy
					// of the campaign then runs day by day and prints both halves' locations until the leader arrives.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_ATTACH").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && cat.armies[i].path.empty() && cat.armies[i].units.size() >= 2 &&
										(pick == SIZE_MAX || cat.armies[i].units.size() > cat.armies[pick].units.size())) pick = i;
							if(pick == SIZE_MAX) { frame_profile << "# attach no army\n"; return; }
							view.selected_army = int(pick); view.selected_armies.assign(1, int(pick)); view.frontend.selected_army = int(pick); view.frontend.selected_count = 1;
							view.activate_ui({preview_ui_action::army_split});
							const size_t half = size_t(view.selected_army);
							frame_profile << "# attach split " << pick << " -> " << half << " targets " << (preview_attach_target(cat, half) == SIZE_MAX ? -1 : int(preview_attach_target(cat, half)));
							view.activate_ui({preview_ui_action::army_attach});
							frame_profile << " attached_to " << int(cat.armies[half].attached_to) << '\n';
							const auto map = view.map_size_texels();
							uint16_t target = 0; size_t steps = 0;
							for(size_t q = 1; q < cat.owners.size(); ++q)
								if(cat.owners[q] == player) {
									const auto path = preview_find_path(cat, cat.armies[pick].location, uint16_t(q), false, map);
									if(path.size() > steps && path.size() <= 4) { steps = path.size(); target = uint16_t(q); }
								}
							preview_catalog copy = cat;
							preview_order_move(copy, unsigned(pick), target, map);
							std::mt19937 dice(3);
							int day = 0;
							for(; day < 200 && (copy.armies[pick].location != target || !copy.armies[pick].path.empty()); ++day) {
								preview_advance_military_day(copy, dice, map);
								if(copy.armies[pick].progress == 0.f || copy.armies[pick].path.empty())
									frame_profile << "# attach day " << day + 1 << " leader " << copy.armies[pick].location << " follower " << copy.armies[half].location
										<< " attached " << int(copy.armies[half].attached_to) << '\n';
							}
							frame_profile << "# attach arrived day " << day << " target " << target << " steps " << steps << " follower at " << copy.armies[half].location << '\n';
						});
					}
					// MERCATOR_FRAME_PROFILE_CULTURE=1: the government view is drawn; the first other-culture row whose Promote is
					// enabled is clicked, then the first accepted row (not the primary) is demoted. Each prints the culture, the
					// diplomatic power and the accepted cultures.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_CULTURE").empty()) {
						view.frontend.open_management(preview_management_page::government);
						view.draw();
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							auto& c = cat.countries[player];
							const auto accepted = [&] { std::string out; for(auto const& k : c.accepted_culture_keys) out += k + ","; return out; };
							frame_profile << "# culture start dip " << c.military.power[1] << " accepted [" << accepted() << "]\n";
							for(size_t row = 0; !view.frontend.culture_row_key(0, row).empty(); ++row) {
								const auto key = view.frontend.culture_row_key(0, row);
								frame_profile << "# culture select " << row << " " << key << " share " << preview_culture_state_share(cat, player, key)
									<< " refusal '" << preview_primary_culture_refusal(cat, player, key) << "'\n";
							}
							for(size_t row = 0; !view.frontend.culture_row_key(1, row).empty(); ++row) {
								const auto key = view.frontend.culture_row_key(1, row);
								const auto refusal = preview_promote_culture_refusal(cat, player, key);
								frame_profile << "# culture other " << row << " " << key << " dev " << preview_culture_state_development(cat, player, key) << " refusal '" << refusal << "'\n";
								if(refusal.empty()) {
									view.activate_ui({preview_ui_action::culture_promote, unsigned(row)});
									frame_profile << "# culture promoted " << key << " dip " << c.military.power[1] << " accepted [" << accepted() << "]\n";
									break;
								}
							}
							for(size_t row = 0; !view.frontend.culture_row_key(0, row).empty(); ++row) {
								const auto key = view.frontend.culture_row_key(0, row);
								if(key == c.culture_key || !preview_demote_culture_refusal(cat, player, key).empty()) continue;
								uint16_t sample = 0;
								for(size_t q = 1; q < cat.owners.size() && !sample; ++q) if(cat.owners[q] == player && cat.province_profiles[q].culture_key == key) sample = uint16_t(q);
								const double before = sample ? preview_province_unrest(cat, sample).total : 0.0;
								view.activate_ui({preview_ui_action::culture_demote, unsigned(row)});
								frame_profile << "# culture demoted " << key << " dip " << c.military.power[1] << " accepted [" << accepted() << "] sample " << sample
									<< " unrest " << before << " -> " << (sample ? preview_province_unrest(cat, sample).total : 0.0) << "\n";
								break;
							}
						});
					}
					// MERCATOR_FRAME_PROFILE_RECRUIT_LEADER=1: the military view's Recruit Admiral / Conquistador / Explorer buttons are
					// clicked in turn; each prints whether it was allowed, the cost and the new leader's frame and pips.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_RECRUIT_LEADER").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							auto& c = cat.countries[player];
							for(unsigned kind = 1; kind <= 3; ++kind) {
								const auto k = preview_leader_kind(kind);
								const size_t before = cat.management[player].roster.size();
								frame_profile << "# recruit_leader kind " << kind << " can " << preview_can_recruit_leader(cat, c, k) << " cost " << preview_recruit_leader_cost(cat, c, k)
									<< " dip " << c.military.power[1] << " mil " << c.military.power[2];
								view.activate_ui({preview_ui_action::recruit_leader, kind});
								frame_profile << " -> dip " << c.military.power[1] << " mil " << c.military.power[2];
								if(cat.management[player].roster.size() > before) {
									auto const& r = cat.management[player].roster.back();
									frame_profile << " new " << simple_fs::native_to_utf8(cat.management[player].leaders.back()) << " frame " << int(r.type) << " pips " << r.pips[0] << r.pips[1] << r.pips[2] << r.pips[3];
								}
								frame_profile << '\n';
							}
						});
					}
					// MERCATOR_FRAME_PROFILE_SCORCH=1: the player's largest land army clicks Scorch Earth; its refusals, then the
					// province's devastation, monthly devastation change, timed modifiers and the military power are printed.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_SCORCH").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && (pick == SIZE_MAX || cat.armies[i].units.size() > cat.armies[pick].units.size())) pick = i;
							if(pick == SIZE_MAX) { frame_profile << "# scorch no army\n"; return; }
							view.selected_army = int(pick); view.selected_armies.assign(1, int(pick)); view.frontend.selected_army = int(pick); view.frontend.selected_count = 1;
							const auto p = cat.armies[pick].location;
							frame_profile << "# scorch army " << pick << " in " << p << " " << simple_fs::native_to_utf8(cat.province_name(p)) << " refusals [";
							for(const auto key : preview_scorch_refusals(cat, pick)) frame_profile << key << ' ';
							frame_profile << "]";
							// Nobody is at war on 11 November 1444: the probe puts the player at war with a neighbour.
							if(cat.wars.empty() || !std::ranges::any_of(cat.wars, [&](auto const& w) { return std::ranges::find(w.attackers, player) != w.attackers.end() || std::ranges::find(w.defenders, player) != w.defenders.end(); })) {
								unsigned enemy = 0;
								for(const auto q : cat.neighbors[p]) if(q < cat.owners.size() && cat.owners[q] && cat.owners[q] != player) { enemy = cat.owners[q]; break; }
								preview_catalog::war w;
								w.attackers = {player};
								w.defenders = {enemy};
								cat.wars.push_back(w);
								frame_profile << " (probe war with " << (enemy ? cat.countries[enemy].tag : std::string("-")) << ")";
							}
							frame_profile << " devastation " << cat.province_devastation[p] << " change " << preview_devastation_change(cat, p) << " mil " << cat.countries[player].military.power[2];
							view.activate_ui({preview_ui_action::army_scorch});
							frame_profile << " -> devastation " << cat.province_devastation[p] << " change " << preview_devastation_change(cat, p) << " mil " << cat.countries[player].military.power[2] << " modifiers";
							for(auto const& m : cat.province_profiles[p].event_modifiers) frame_profile << ' ' << m.name << " until " << m.until;
							frame_profile << " refusals now [";
							for(const auto key : preview_scorch_refusals(cat, pick)) frame_profile << key << ' ';
							frame_profile << "]\n";
						});
					}
					// MERCATOR_FRAME_PROFILE_FORCE_MARCH=1: the player's largest idle army, without and then with enable_forced_march
					// (granted for the probe, as a policy would), clicks Forced March; then the same march to the farthest own
					// province within 8 steps runs on two copies of the campaign, on and off, and the days, military power and
					// morale are printed. With MERCATOR_FRAME_PROFILE_FORCE_MARCH_CAPTURE=<file.bmp> the troop panel is saved.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_FORCE_MARCH").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size(); ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && cat.armies[i].path.empty() && cat.armies[i].state == preview_army::activity::idle &&
										(pick == SIZE_MAX || cat.armies[i].units.size() > cat.armies[pick].units.size())) pick = i;
							if(pick == SIZE_MAX) { frame_profile << "# force_march no army\n"; return; }
							view.selected_army = int(pick); view.selected_armies.assign(1, int(pick)); view.frontend.selected_army = int(pick); view.frontend.selected_count = 1;
							frame_profile << "# force_march army " << pick << " refusal before '" << preview_force_march_refusal(cat, pick) << "'";
							view.activate_ui({preview_ui_action::army_force_march});
							frame_profile << " on " << cat.armies[pick].forced_march;
							cat.countries[player].start_modifiers["enable_forced_march"] = 1;
							const double power = cat.countries[player].military.power[2];
							view.activate_ui({preview_ui_action::army_force_march});
							frame_profile << " | granted: on " << cat.armies[pick].forced_march << " cost " << preview_force_march_cost(cat, cat.countries[player]) << " mil " << power << '\n';
							const auto map = view.map_size_texels();
							uint16_t target = 0; size_t steps = 0;
							for(size_t q = 1; q < cat.owners.size(); ++q)
								if(cat.owners[q] == player) {
									const auto path = preview_find_path(cat, cat.armies[pick].location, uint16_t(q), false, map);
									if(path.size() <= 8 && path.size() > steps) { steps = path.size(); target = uint16_t(q); }
								}
							for(const bool on : {false, true}) {
								preview_catalog copy = cat;
								auto& a = copy.armies[pick];
								a.forced_march = on;
								for(auto& r : a.units) r.morale = 0.5f;
								const double start_power = copy.countries[player].military.power[2];
								preview_order_move(copy, unsigned(pick), target, map);
								std::mt19937 dice(7);
								int days = 0;
								while(!copy.armies[pick].path.empty() && days < 400) { preview_advance_military_day(copy, dice, map); ++days; }
								frame_profile << "# force_march " << (on ? "on " : "off") << " steps " << steps << " to " << target << " days " << days
									<< " mil " << start_power << " -> " << copy.countries[player].military.power[2] << " still_on " << copy.armies[pick].forced_march << '\n';
							}
						});
						if(const auto shot = env_text(L"MERCATOR_FRAME_PROFILE_FORCE_MARCH_CAPTURE"); !shot.empty()) {
							for(int i = 0; i < 3; ++i) { view.draw(); glFinish(); }
							view.capture(std::filesystem::path(shot));
						}
					}
					// MERCATOR_FRAME_PROFILE_LEADER=1: the player's first army is selected and its leader button clicked; Recruit
					// General is clicked in the picker and the new general chosen; the picker is opened again and, with
					// MERCATOR_FRAME_PROFILE_LEADER_CAPTURE=<file.bmp>, drawn and saved.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_LEADER").empty()) {
						view.sim_transaction([&] {
							auto& cat = view.data.catalog;
							const unsigned player = unsigned(view.frontend.playing_country());
							size_t pick = SIZE_MAX;
							for(size_t i = 0; i < cat.armies.size() && pick == SIZE_MAX; ++i)
								if(cat.armies[i].owner == player && !cat.armies[i].navy && !cat.armies[i].units.empty()) pick = i;
							if(pick == SIZE_MAX || player >= cat.management.size()) return;
							view.selected_army = int(pick);
							view.selected_armies.assign(1, int(pick));
							view.frontend.selected_army = int(pick);
							view.frontend.selected_count = 1;
							const auto before = cat.armies[pick].general;
							view.activate_ui({preview_ui_action::leader_open, 0});
							const int opened = view.frontend.leader_select_army;
							view.activate_ui({preview_ui_action::recruit_general, 0});
							const int recruited = int(cat.management[player].leader_frames.size()) - 1;
							view.activate_ui({preview_ui_action::leader_choose, unsigned(recruited + 1)});
							frame_profile << "# leader army " << simple_fs::native_to_utf8(cat.armies[pick].name) << " opened " << opened
								<< " before '" << simple_fs::native_to_utf8(before) << "' after '" << simple_fs::native_to_utf8(cat.armies[pick].general)
								<< "' pips " << cat.armies[pick].general_pips[0] << '/' << cat.armies[pick].general_pips[1] << '/' << cat.armies[pick].general_pips[2]
								<< '/' << cat.armies[pick].general_pips[3] << " leader " << cat.armies[pick].leader << " picker " << view.frontend.leader_select_army;
							size_t fits = 0;
							for(size_t l = 0; l < cat.management[player].leader_frames.size(); ++l) fits += preview_leader_fits(cat, cat.armies[pick], int(l));
							frame_profile << " generals " << fits << '\n';
							for(auto const& r : cat.management[player].roster)
								frame_profile << "# roster id " << r.id << " type " << int(r.type) << " name " << simple_fs::native_to_utf8(r.name) << " pips "
									<< r.pips[0] << '/' << r.pips[1] << '/' << r.pips[2] << '/' << r.pips[3] << " recruited " << r.recruited
									<< " death " << r.death << " army " << preview_leader_army(cat, player, int(&r - cat.management[player].roster.data())) << '\n';
							// The military view's row buttons: detach every other general in command, then dismiss the unassigned.
							auto& roster = cat.management[player].roster;
							for(size_t l = 0; l < roster.size(); ++l) {
								if(int(l) == cat.armies[pick].leader) continue;
								const auto detach = preview_detach_leader_refusal(cat, player, l);
								if(preview_leader_army(cat, player, int(l)) != SIZE_MAX) view.activate_ui({preview_ui_action::leader_detach, unsigned(l + 1)});
								const auto dismiss = preview_dismiss_leader_refusal(cat, player, l);
								view.activate_ui({preview_ui_action::leader_dismiss, unsigned(l + 1)});
								frame_profile << "# leader_row " << simple_fs::native_to_utf8(roster[l].name) << " detach '" << detach << "' dismiss '" << dismiss
									<< "' army " << preview_leader_army(cat, player, int(l)) << " death " << roster[l].death << " listed " << preview_leader_listed(cat, player, l) << '\n';
							}
							view.activate_ui({preview_ui_action::leader_open, 0});
						});
						if(const auto shot = env_text(L"MERCATOR_FRAME_PROFILE_LEADER_CAPTURE"); !shot.empty()) {
							for(int i = 0; i < 3; ++i) { view.draw(); glFinish(); }
							view.capture(std::filesystem::path(shot));
						}
					}
					// MERCATOR_FRAME_PROFILE_RECRUIT_GENERAL=1: the player clicks Recruit General (the military view's button action)
					// three times; each click prints the cost, the military power before and after, and the new general's pips.
					if(!env_text(L"MERCATOR_FRAME_PROFILE_RECRUIT_GENERAL").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const unsigned player = unsigned(view.frontend.playing_country());
						if(!player || player >= cat.management.size()) return;
						auto& c = cat.countries[player];
						for(int click = 0; click < 3; ++click) {
							const double before = c.military.power[2], cost = preview_recruit_general_cost(cat, c);
							const size_t leaders = cat.management[player].leader_frames.size();
							view.activate_ui({preview_ui_action::recruit_general, 0});
							frame_profile << "# recruit_general " << c.tag << " tradition " << c.military.army_tradition << " cost " << cost
								<< " mil " << before << " -> " << c.military.power[2];
							if(cat.management[player].leader_frames.size() > leaders) {
								auto const& f = cat.management[player].leader_frames.back();
								frame_profile << " pips " << int(f[1]) - 1 << '/' << int(f[2]) - 1 << '/' << int(f[3]) - 1 << '/' << int(f[4]) - 1
									<< " name " << simple_fs::native_to_utf8(cat.management[player].leaders.back());
							}
							frame_profile << '\n';
						}
					});
					if(!env_text(L"MERCATOR_FRAME_PROFILE_DECISION").empty()) view.sim_transaction([&] {
						auto& cat = view.data.catalog;
						const unsigned player = unsigned(view.frontend.playing_country());
						const preview_trigger_scope scope{&cat, player, view.frontend.event_year};
						size_t pick = cat.decisions.size();
						for(size_t d = 0; d < cat.decisions.size() && pick == cat.decisions.size(); ++d) {
							auto const& dec = cat.decisions[d];
							auto const& doc = *cat.event_documents[dec.document];
							if(dec.effect && (!dec.potential || preview_eval_trigger(doc, dec.potential, scope) == true) &&
									(!dec.allow || preview_eval_trigger(doc, dec.allow, scope) == true)) pick = d;
						}
						if(pick < cat.decisions.size())
							frame_profile << "# decision_tooltip " << simple_fs::native_to_utf8(preview_decision_tooltip(cat, pick, player, view.frontend.event_year)) << '\n';
						const size_t before = cat.decisions_taken.size();
						if(pick < cat.decisions.size()) view.activate_ui({preview_ui_action::take_decision, unsigned(pick + 1)});
						frame_profile << "# decision " << (pick < cat.decisions.size() ? cat.decisions[pick].key : std::string("none")) << " taken "
							<< cat.decisions_taken.size() - before << '\n';
					});
					view.sim_transaction([&] {
						view.activate_ui({preview_ui_action::take_loan});
						view.sim_stop_day = profile_until_day;
						view.clock.pause(false);
					});
					frame_profile << "# command_at " << state.current_date.value << '\n';
					continue;
				}
				// MERCATOR_FRAME_PROFILE_UNTIL_DAY=<day>: profile until the clock stops at that day instead of a number of frames.
				if(view.sim_stop_day >= 0 ? view.clock.running || int(state.current_date.value) < view.sim_stop_day : --profile_frames > 0)
					continue;
				view.stop_sim_worker(); // its last days are in the date written below and in the profile
				frame_profile << "# end_day " << state.current_date.value << '\n';
				preview_sampler::instance().finish();
				if(char state_path[512] = {}; GetEnvironmentVariableA("MERCATOR_STATE_DUMP", state_path, sizeof(state_path)))
					view.write_state_dump(state_path);
				std::vector<std::pair<double, std::string>> parts;
				for(auto const& [name, ms] : preview_clock_profile::ms) parts.emplace_back(ms, name);
				std::ranges::sort(parts, std::greater{});
				for(auto const& [ms, name] : parts) frame_profile << "# " << name << ' ' << ms << '\n';
				return 0;
			}
			if(!IsIconic(view.hwnd)) {
				view.draw();
#ifdef MERCATOR_EU4_PREVIEW
				if(water_capture && water_capture->due(now)) {
					const auto drawn = std::chrono::steady_clock::now();
					const auto date = state.current_date;
					water_capture->read(view);
					const auto before_swap = std::chrono::steady_clock::now();
					if(!SwapBuffers(state.win_ptr->opengl_window_dc) || state.current_date != date)
						throw std::runtime_error("Paused water capture could not present a frame at the starting date");
					const auto presented = std::chrono::steady_clock::now();
					const auto ms = [](auto elapsed) { return std::chrono::duration<double, std::milli>(elapsed).count(); };
					if(water_capture->presented(view, *imported, now, ms(drawn - now), ms(presented - before_swap))) return 0;
					continue;
				}
#endif
				SwapBuffers(state.win_ptr->opengl_window_dc);
			} else Sleep(20);
		}
		return 0;
	} catch(std::exception const& error) {
		if(verify) std::ofstream(report) << error.what() << '\n';
#ifdef MERCATOR_EU4_PREVIEW
		else if(!water_output.empty()) std::ofstream(water_output / "water-capture-error.txt") << error.what() << '\n';
#endif
		else window::emit_error_message(error.what(), false);
		return 1;
	}
}
}
