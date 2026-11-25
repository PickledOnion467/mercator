#pragma once

#include "gui_element_types.hpp"
#include "gui_chat_window.hpp"
#include "serialization.hpp"

namespace ui {

// Declared in gui_main_menu.cpp.  Keeping the declaration here lets the
// frontend use the same options window as the rest of the lobby without
// pulling the entire main-menu implementation into this header.
void show_main_menu_nation_picker(sys::state& state);

// Victoria 2's temp_frontend.gui supplies the original startup artwork.  The
// lobby remains Alice's own (and fully functional) country/save picker behind
// this panel; these buttons simply make that picker the next screen.
class startup_open_lobby_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		if(state.ui_state.main_menu_win)
			state.ui_state.main_menu_win->set_visible(state, false);
		// The map stops being the country-selection preview here, so restore
		// the normal game fog immediately instead of waiting for a game tick.
		state.map_state.map_data.update_fog_of_war(state);
		// This is inert for normal players, but lets an automated renderer test
		// leave the frontend through the exact same lobby path before selecting
		// its requested country and issuing the ordinary start-game command.
		game_scene::autostart_test_nation_if_requested(state);
	}
};

// The original multiplayer screen: name, address and password, then a check of the server before the game is started anew
// with the scenario that the server plays.
void open_startup_multiplayer(sys::state& state, bool open);
// Disconnects and starts the game anew at its main menu.
void leave_multiplayer(sys::state& state);

class startup_multiplayer_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		open_startup_multiplayer(state, true);
	}
};

class startup_mp_label : public simple_text_element_base {
public:
	std::string label;
	void show(sys::state& state, std::string const& text) {
		label = text;
		set_text(state, label);
	}
	void on_reset_text(sys::state& state) noexcept override {
		simple_text_element_base::on_reset_text(state);
		if(!label.empty())
			set_text(state, label);
	}
};

class startup_mp_edit_box : public edit_box_element_base {
public:
	bool is_secret = false;
	bool draw_frame = false;
	size_t max_length = 47;
	startup_mp_edit_box* next = nullptr;

	void set_value(sys::state& state, std::string const& value) {
		set_text(state, value);
		edit_index = int32_t(value.size());
	}
	std::string value(sys::state& state) {
		return std::string(get_text(state));
	}
	void edit_box_update(sys::state& state, std::string_view s) noexcept override {
		if(s.size() > max_length)
			set_value(state, std::string(s.substr(0, max_length)));
	}
	message_result on_lbutton_down(sys::state& state, int32_t x, int32_t y, sys::key_modifiers mods) noexcept override {
		edit_index = int32_t(get_text(state).size());
		return edit_box_element_base::on_lbutton_down(state, x, y, mods);
	}
	message_result on_key_down(sys::state& state, sys::virtual_key key, sys::key_modifiers mods) noexcept override;
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		auto const focused = state.ui_state.edit_target == this;
		if(draw_frame) {
			auto const w = float(base_data.size.x);
			auto const h = float(base_data.size.y);
			ogl::render_solid_rect(state, float(x), float(y), w, h, 0.64f, 0.51f, 0.30f, rotation::upright, false, false);
			ogl::render_solid_rect(state, float(x + 1), float(y + 1), w - 2.f, h - 2.f, 0.10f, 0.03f, 0.01f, rotation::upright, false, false);
		}
		auto const real_text = value(state);
		if(is_secret)
			set_text(state, std::string(real_text.size(), '*'));
		if(focused)
			edit_box_element_base::render(state, x, y + (draw_frame ? 4 : 0));
		else
			simple_text_element_base::render(state, x, y + (draw_frame ? 4 : 0));
		if(is_secret)
			set_text(state, real_text);
	}
};

class startup_mp_button : public button_element_base {
public:
	int32_t purpose = 0; // 0: join, 1: host, 2: back
	std::string label;
	void on_reset_text(sys::state& state) noexcept override {
		button_element_base::on_reset_text(state);
		if(!label.empty())
			set_button_text(state, label);
	}
	void button_action(sys::state& state) noexcept override;
};

class startup_multiplayer_window : public window_element_base {
	dcon::gui_def_id edit_def;
	dcon::gui_def_id label_def;
	startup_mp_edit_box* name_box = nullptr;
	startup_mp_edit_box* address_box = nullptr;
	startup_mp_edit_box* password_box = nullptr;
	startup_mp_label* status = nullptr;
	std::thread worker;
	std::atomic<bool> finished = false;
	bool busy = false;
	network::probe_result answer;
	// servers with a website: alice_connect.exe logs in, downloads, and starts the game; it reports line by line
	bool through_website = false;
	std::atomic<bool> helper_launched = false;
	std::mutex progress_lock;
	std::string progress;
	std::string shown_progress;
	void* helper_process = nullptr;

	bool start_helper(std::string const& address, std::string const& player, std::string const& password);
	void stop_helper();
	startup_mp_edit_box* add_row(sys::state& state, int16_t y, std::string const& text, bool secret);
	std::string entered_name(sys::state& state);
	void remember(sys::state& state);
	void launch(sys::state& state, native_string const& scenario, bool hosting);
public:
	~startup_multiplayer_window();
	void on_create(sys::state& state) noexcept override;
	void render(sys::state& state, int32_t x, int32_t y) noexcept override;
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override;
	message_result test_mouse(sys::state& state, int32_t x, int32_t y, mouse_probe_type type) noexcept override {
		return message_result::consumed;
	}
	void press(sys::state& state, int32_t purpose);
	void press_for_test(sys::state& state) {
		if(auto const password = std::getenv("ALICE_MENU_TEST_PASSWORD"); password && password_box)
			password_box->set_value(state, password);
		press(state, 0);
	}
};

class startup_load_game_button : public startup_open_lobby_button {
public:
	void on_create(sys::state& state) noexcept override {
		button_element_base::on_create(state);
		set_button_text(state, "Load Game");
	}
};

class startup_background_button : public button_element_base { };

class startup_options_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		// Keep the startup frontend active: its settings overlay is attached to
		// the same UI tree and therefore opens over the menu artwork.
		show_main_menu_nation_picker(state);
	}
};

class startup_exit_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		window::close_window(state);
	}
};

class startup_main_menu_window : public window_element_base {
public:
	void on_create(sys::state& state) noexcept override {
		window_element_base::on_create(state);
		// `nudge_button` belongs to this nested panel, rather than the outer
		// country-selection frontend.
		if(auto* nudge = get_child_by_name(state, "nudge_button"))
			nudge->set_visible(state, false);
		// nothing is behind these
		for(auto const* name : { "homepage_button", "forum_button", "facebook_button", "twitter_button" }) {
			if(auto* link = get_child_by_name(state, name))
				link->set_visible(state, false);
		}
		// Load Game is in the place of the tutorial, which GFM keeps off the screen
		auto* load = get_child_by_name(state, "tutorial_button");
		auto* credits = get_child_by_name(state, "credits_button");
		if(load && credits && load->base_data.position.x > 2000) {
			load->base_data.position = credits->base_data.position;
			credits->set_visible(state, false);
		}
	}

	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "multi_player_button") {
			return make_element_by_type<startup_multiplayer_button>(state, id);
		} else if(name == "single_player_button" || name == "load_game_button") {
			return make_element_by_type<startup_open_lobby_button>(state, id);
		} else if(name == "tutorial_button") {
			// The original third slot is the requested Load Game path.
			return make_element_by_type<startup_load_game_button>(state, id);
		} else if(name == "settings_button") {
			return make_element_by_type<startup_options_button>(state, id);
		} else if(name == "exit_button") {
			return make_element_by_type<startup_exit_button>(state, id);
		}
		return nullptr;
	}
};

// The original 1920-wide frontend art begins 930 UI pixels to the left of the
// screen centre.  Keep this useful launcher panel immediately to its left on
// wide screens, while clamping it to the visible viewport at narrower widths.
class startup_sidebar_window : public window_element_base {
	void place_against_frontend_art(sys::state& state) noexcept {
		auto const canvas_width = ui_width(state);
		auto const panel_width = int32_t(base_data.size.x);
		auto const hero_left = canvas_width / 2 - 930;
		auto const max_left = std::max(18, canvas_width - panel_width - 18);
		auto const left = std::clamp(hero_left - panel_width, 18, max_left);

		base_data.position.x = int16_t(left - canvas_width / 2);
		base_data.position.y = int16_t(-base_data.size.y / 2);
	}

public:
	void on_create(sys::state& state) noexcept override {
		window_element_base::on_create(state);
		place_against_frontend_art(state);
	}

	void on_update(sys::state& state) noexcept override {
		// Resolution and UI-scale changes do not recreate this menu, so update
		// its anchor whenever Alice updates the frontend tree.
		place_against_frontend_art(state);
	}

	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "alice_sidebar_multi_player") {
			return make_element_by_type<startup_multiplayer_button>(state, id);
		} else if(name == "alice_sidebar_single_player") {
			return make_element_by_type<startup_open_lobby_button>(state, id);
		} else if(name == "alice_sidebar_load_game") {
			return make_element_by_type<startup_load_game_button>(state, id);
		} else if(name == "alice_sidebar_options") {
			return make_element_by_type<startup_options_button>(state, id);
		} else if(name == "alice_sidebar_exit") {
			return make_element_by_type<startup_exit_button>(state, id);
		}
		return nullptr;
	}
};

class startup_frontend_window : public window_element_base {
	bool menu_test_done = false;
	element_base* painting = nullptr; // one for the whole screen (GFM) instead of a band between two strips

	void render_painting(sys::state& state) noexcept {
		auto const& gfx = state.ui_defs.gfx[painting->base_data.data.image.gfx_object];
		if(!gfx.primary_texture_handle)
			return;
		// covers the screen whatever its shape; the picture has a black edge of 36
		constexpr float edge = 36.0f;
		float const width = float(painting->base_data.size.x);
		float const height = float(painting->base_data.size.y);
		float const scale = std::max(1.0f, std::max(float(ui_width(state)) / (width - 2.0f * edge), float(ui_height(state)) / (height - 2.0f * edge)));
		ogl::render_textured_rect(state, ogl::color_modification::none, (float(ui_width(state)) - width * scale) / 2.0f, (float(ui_height(state)) - height * scale) / 2.0f,
			width * scale, height * scale, ogl::get_texture_handle(state, gfx.primary_texture_handle, gfx.is_partially_transparent()),
			ui::rotation::upright, gfx.is_vertically_flipped(), false);
	}

	void render_frontend_strip(sys::state& state, std::string_view source_name) noexcept {
		auto* const source = get_child_by_name(state, source_name);
		if(!source || source->base_data.get_element_type() != element_type::image)
			return;

		auto const gid = source->base_data.data.image.gfx_object;
		if(!gid)
			return;
		auto const& gfx = state.ui_defs.gfx[gid];
		if(!gfx.primary_texture_handle)
			return;

		// The vanilla frontend is a fixed-width canvas, so its regular image
		// children are clipped at the old 1920-era edge on ultrawide displays.
		// Render the existing tile texture directly across the actual UI canvas.
		auto const width = int32_t(source->base_data.size.x);
		auto const height = int32_t(source->base_data.size.y);
		if(width <= 0 || height <= 0)
			return;
		auto const y = child_relative_location(state, *this, *source).y;
		auto const step = std::max(1, width - 3);
		for(int32_t x = 0; x < ui_width(state); x += step) {
			ogl::render_textured_rect(state, ogl::color_modification::none, float(x), float(y),
				float(width), float(height), ogl::get_texture_handle(state, gfx.primary_texture_handle,
				gfx.is_partially_transparent()), source->base_data.get_rotation(), gfx.is_vertically_flipped(), false);
		}
	}

public:
	void on_create(sys::state& state) noexcept override {
		window_element_base::on_create(state);
		// These ten child sprites are replaced by the fullscreen draws below.
		// Keep their definitions as the source of the original textures and Y positions.
		for(auto const* name : { "frontend_toptile1", "frontend_toptile2", "frontend_toptile3", "frontend_toptile4", "frontend_toptile5",
			"frontend_bottomtile1", "frontend_bottomtile2", "frontend_bottomtile3", "frontend_bottomtile4", "frontend_bottomtile5" }) {
			if(auto* child = get_child_by_name(state, name))
				child->set_visible(state, false);
		}
		if(auto* backdrop = get_child_by_name(state, "frontend_backdrop"); backdrop && backdrop->base_data.get_element_type() == element_type::image
			&& backdrop->base_data.data.image.gfx_object && backdrop->base_data.size.y > 900) {
			painting = backdrop;
			painting->set_visible(state, false);
		}
		// This is a developer placement tool from the original frontend, not a
		// player-facing startup action.
		if(auto* nudge = get_child_by_name(state, "nudge_button"))
			nudge->set_visible(state, false);
	}

	void on_update(sys::state& state) noexcept override {
		// Renderer verification needs to enter a real scenario, not merely open
		// the country-selection UI.  This opt-in harness deliberately follows
		// the normal start-game command, while bypassing the launcher/menu so a
		// repeatable close-range unit check can be automated.  It is completely
		// inert for ordinary launches.
		if(state.network_mode != sys::network_mode_type::single_player) {
			// started as host or to join somebody: straight to the lobby
			set_visible(state, false);
			state.map_state.map_data.update_fog_of_war(state);
			state.game_state_updated.store(true, std::memory_order::release); // the lobby behind it has not been filled yet
			return;
		}
		// automated tests: "open" shows the multiplayer screen, "join" also presses its button
		if(auto const test = std::getenv("ALICE_MENU_TEST"); test && !menu_test_done) {
			menu_test_done = true;
			open_startup_multiplayer(state, true);
			if(auto* w = get_child_by_name(state, "multiplayer_menu"); w && test[0] == 'j')
				static_cast<startup_multiplayer_window*>(w)->press_for_test(state);
		}
		if(std::getenv("ALICE_AUTOSTART_TAG")) {
			set_visible(state, false);
			state.map_state.map_data.update_fog_of_war(state);
			game_scene::autostart_test_nation_if_requested(state);
		}
	}

	void render(sys::state& state, int32_t, int32_t) noexcept override {
		// The original `Background` is a launcher-era tile rather than a real
		// viewport backdrop.  On wide Alice canvases it leaves the map exposed
		// outside its old 320-pixel layout.  Start with an opaque neutral base;
		// then the unmodified Victoria 2 artwork and controls render above it.
		ogl::render_solid_rect(state, 0.0f, 0.0f, float(ui_width(state)), float(ui_height(state)),
			0.0f, 0.0f, 0.0f, rotation::upright, false, false);
		if(painting) {
			render_painting(state);
			return;
		}
		render_frontend_strip(state, "frontend_toptile1");
		render_frontend_strip(state, "frontend_bottomtile1");
	}

	message_result test_mouse(sys::state& state, int32_t, int32_t, mouse_probe_type) noexcept override {
		// Consume empty-background input as well: otherwise the map beneath the
		// frontend still receives hover events and shows province tooltips.
		return message_result::consumed;
	}

	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		// Window child names are normalised to lowercase by Alice before this
		// factory is called.  This must therefore be lowercase even though the
		// original Victoria 2 definition spells it `Background`.
		if(name == "background")
			return make_element_by_type<startup_background_button>(state, id);
		if(name == "mainmenu_panel")
			return make_element_by_type<startup_main_menu_window>(state, id);
		// These are sibling panels in temp_frontend.gui.  Victoria 2 toggles
		// them off during startup, while Alice otherwise creates them all at
		// once.  Suppress them until their corresponding flows are implemented.
		if(name == "multiplayer_menu")
			return make_element_by_type<startup_multiplayer_window>(state, id);
		if(name == "multiplayer_connect_menu" ||
			name == "tutorial_panel" || name == "tutorial_chapters_basic" ||
			name == "tutorial_chapters_medium" || name == "tutorial_chapters_advanced" ||
			name == "settings") {
			return make_element_by_type<invisible_element>(state, id);
		}
		return nullptr;
	}
};

class nation_picker_poptypes_chart : public piechart<dcon::pop_type_id> {
protected:
	void on_update(sys::state& state) noexcept override {
		distribution.clear();
		auto n = retrieve<dcon::nation_id>(state, parent);
		for(auto pt : state.world.in_pop_type) {
			auto amount = state.world.nation_get_demographics(n, demographics::to_key(state, pt));
			distribution.emplace_back(pt.id, amount);
		}
		update_chart(state);
	}
};

class nation_picker_cultures_chart : public piechart<dcon::culture_id> {
protected:
	void on_update(sys::state& state) noexcept override {
		distribution.clear();
		auto n = retrieve<dcon::nation_id>(state, parent);
		for(auto c : state.world.in_culture) {
			auto amount = state.world.nation_get_demographics(n, demographics::to_key(state, c));
			distribution.emplace_back(c.id, amount);
		}
		update_chart(state);
	}
};

class nation_picker_ideologies_chart : public piechart<dcon::ideology_id> {
protected:
	void on_update(sys::state& state) noexcept override {
		distribution.clear();
		auto n = retrieve<dcon::nation_id>(state, parent);
		for(auto c : state.world.in_ideology) {
			auto amount = state.world.nation_get_demographics(n, demographics::to_key(state, c));
			distribution.emplace_back(c.id, amount);
		}
		update_chart(state);
	}
};

class nation_details_window : public window_element_base {
	int16_t piechart_offset = 0;
	element_base* overlay1 = nullptr;
	element_base* overlay2 = nullptr;
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "player_shield") {
			return make_element_by_type<flag_button>(state, id);
		} else if(name == "flag_overlay") {
			return make_element_by_type<nation_flag_frame>(state, id);
		} else if(name == "selected_nation_totalrank") {
			return make_element_by_type<nation_rank_badge_text>(state, id);
		} else if(name == "selected_nation_label") {
			return make_element_by_type<generic_name_text<dcon::nation_id>>(state, id);
		} else if(name == "selected_countrystatus") {
			return make_element_by_type<nation_status_text>(state, id);
		} else if(name == "selected_fog") {
			return make_element_by_type<nation_government_type_text>(state, id);
		} else if(name == "selected_prestige_rank") {
			return make_element_by_type<nation_prestige_rank_text>(state, id);
		} else if(name == "selected_industry_rank") {
			return make_element_by_type<nation_industry_rank_text>(state, id);
		} else if(name == "selected_military_rank") {
			return make_element_by_type<nation_military_rank_text>(state, id);
		} else if(name == "selected_population_amount") {
			return make_element_by_type<nation_population_text>(state, id);
		} else if(name == "selected_population_chart") {
			// at left
			auto aptr = make_element_by_type<nation_picker_cultures_chart>(state, id);
			if(piechart_offset == 0)
				piechart_offset = aptr->base_data.size.x + 4;
			aptr->base_data.position.x -= piechart_offset;
			add_child_to_front(std::move(aptr));
			// at middle
			auto bptr = make_element_by_type<nation_picker_ideologies_chart>(state, id);
			add_child_to_front(std::move(bptr));
			// at right
			auto cptr = make_element_by_type<nation_picker_poptypes_chart>(state, id);
			cptr->base_data.position.x += piechart_offset;
			// bring overlays on top
			if(overlay1)
				move_child_to_front(overlay1);
			if(overlay2)
				move_child_to_front(overlay2);
			return cptr;
		} else if(name == "selected_population_chart_overlay") {
			// at left
			auto aptr = make_element_by_type<image_element_base>(state, id);
			if(piechart_offset == 0)
				piechart_offset = aptr->base_data.size.x + 4;
			aptr->base_data.position.x -= piechart_offset;
			overlay1 = aptr.get();
			add_child_to_front(std::move(aptr));
			// at middle
			auto bptr = make_element_by_type<image_element_base>(state, id);
			overlay2 = bptr.get();
			add_child_to_front(std::move(bptr));
			// at right
			auto cptr = make_element_by_type<image_element_base>(state, id);
			cptr->base_data.position.x += piechart_offset;
			return cptr;
		} else if(name == "wars_overlappingbox") {
			auto ptr = make_element_by_type<overlapping_enemy_flags>(state, id);
			ptr->base_data.position.y -= 8 - 1; // Nudge
			return ptr;
		} else if(name == "allies_overlappingbox") {
			auto ptr = make_element_by_type<overlapping_ally_flags>(state, id);
			ptr->base_data.position.y -= 8 - 1; // Nudge
			return ptr;
		} else if(name == "puppets_overlappingbox") {
			auto ptr = make_element_by_type<overlapping_puppet_flags>(state, id);
			ptr->base_data.position.y -= 8 - 1; // Nudge
			ptr->base_data.position.x += 20;
			return ptr;
		} else if(name == "puppets_label") {
			auto ptr = make_element_by_type<nation_puppet_list_label>(state, id);
			return ptr;
		}

		return nullptr;
	}
};


struct save_item {
	native_string file_name;
	uint64_t timestamp = 0;
	sys::date save_date;
	dcon::national_identity_id save_flag;
	dcon::government_type_id as_gov;
	bool is_new_game = false;
	std::string name = "fe_new_game";

	bool is_bookmark() const {
		return file_name.starts_with(NATIVE("bookmark_"));
	}

	bool operator==(save_item const& o) const {
		return save_flag == o.save_flag && as_gov == o.as_gov && save_date == o.save_date && is_new_game == o.is_new_game && file_name == o.file_name && timestamp == o.timestamp;
	}
	bool operator!=(save_item const& o) const {
		return !(*this == o);
	}
};

class select_save_game : public button_element_base {
public:
	void on_create(sys::state& state) noexcept override {
		button_element_base::on_create(state);
		disabled = state.network_mode == sys::network_mode_type::client;
	}

	void button_action(sys::state& state) noexcept override {
		save_item* i = retrieve< save_item*>(state, parent);
		if(!i->is_new_game && i->file_name == state.loaded_save_file)
			return;

		window::change_cursor(state, window::cursor_type::busy); //show busy cursor so player doesn't question
		if(state.ui_state.request_window)
			static_cast<ui::diplomacy_request_window*>(state.ui_state.request_window)->messages.clear();
		if(state.ui_state.msg_window)
			static_cast<ui::message_window*>(state.ui_state.msg_window)->messages.clear();
		if(state.ui_state.request_topbar_listbox)
			static_cast<ui::diplomatic_message_topbar_listbox*>(state.ui_state.request_topbar_listbox)->messages.clear();
		if(state.ui_state.msg_log_window)
			static_cast<ui::message_log_window*>(state.ui_state.msg_log_window)->messages.clear();
		for(const auto& win : land_combat_end_popup::land_reports_pool)
			win->set_visible(state, false);
		for(const auto& win : naval_combat_end_popup::naval_reports_pool)
			win->set_visible(state, false);
		ui::clear_event_windows(state);

		state.network_state.save_slock.store(true, std::memory_order::release);
		std::vector<dcon::nation_id> players;
		for(const auto n : state.world.in_nation)
			if(state.world.nation_get_is_player_controlled(n))
				players.push_back(n);
		dcon::nation_id old_local_player_nation = state.local_player_nation;
		state.preload();
		bool loaded = false;
		if(i->is_new_game) {
			if(!sys::try_read_scenario_as_save_file(state, state.loaded_scenario_file)) {
				auto msg = std::string("Scenario file ") + simple_fs::native_to_utf8(state.loaded_scenario_file) + " could not be loaded.";
				ui::popup_error_window(state, "Scenario Error", msg);
			} else {
				loaded = true;
			}
		} else {
			if(!sys::try_read_save_file(state, i->file_name)) {
				auto msg = std::string("Save file ") + simple_fs::native_to_utf8(i->file_name) + " could not be loaded.";
				ui::popup_error_window(state, "Save Error", msg);
				state.save_list_updated.store(true, std::memory_order::release); //update savefile list
				//try loading save from scenario so we atleast have something to work on
				if(!sys::try_read_scenario_as_save_file(state, state.loaded_scenario_file)) {
					auto msg2 = std::string("Scenario file ") + simple_fs::native_to_utf8(state.loaded_scenario_file) + " could not be loaded.";
					ui::popup_error_window(state, "Scenario Error", msg2);
				} else {
					loaded = true;
				}
			} else {
				loaded = true;
			}
		}
		if(loaded) {
			/* Updating this flag lets the network state know that we NEED to send the
			savefile data, otherwise it is safe to assume the client has its own data
			friendly reminder that, scenario loading and reloading ends up with different outcomes */
			state.network_state.is_new_game = false;
			if(state.network_mode == sys::network_mode_type::host) {
				/* Save the buffer before we fill the unsaved data */
				state.local_player_nation = dcon::nation_id{ };
				network::write_network_save(state);
				state.fill_unsaved_data();
				for(const auto n : players)
					state.world.nation_set_is_player_controlled(n, true);
				state.local_player_nation = old_local_player_nation;
				assert(state.world.nation_get_is_player_controlled(state.local_player_nation));
				/* Now send the saved buffer before filling the unsaved data to the clients
				henceforth. */
				command::payload c;
				memset(&c, 0, sizeof(command::payload));
				c.type = command::command_type::notify_save_loaded;
				c.source = state.local_player_nation;
				c.data.notify_save_loaded.target = dcon::nation_id{};
				network::broadcast_save_to_clients(state, c, state.network_state.current_save_buffer.get(), state.network_state.current_save_length, state.network_state.current_save_checksum);
			} else {
				state.fill_unsaved_data();
			}
		}
		/* Savefiles might load with new railroads, so for responsiveness we
		   update whenever one is loaded. */
		state.map_state.set_selected_province(dcon::province_id{});
		state.map_state.unhandled_province_selection = true;
		state.railroad_built.store(true, std::memory_order::release);
		state.network_state.save_slock.store(false, std::memory_order::release);
		state.game_state_updated.store(true, std::memory_order_release);

		window::change_cursor(state, window::cursor_type::normal); //normal cursor now
	}
	void on_update(sys::state& state) noexcept override {
		save_item* i = retrieve< save_item*>(state, parent);
		frame = i->file_name == state.loaded_save_file ? 1 : 0;
	}
};

class save_flag : public button_element_base {
protected:
	GLuint flag_texture_handle = 0;
	bool visible = false;
public:
	void button_action(sys::state& state) noexcept override { }

	void on_update(sys::state& state) noexcept  override {
		save_item* i = retrieve< save_item*>(state, parent);
		auto tag = i->save_flag;
		auto gov = i->as_gov;
		visible = !i->is_new_game && !i->is_bookmark();

		if(!visible)
			return;

		if(!bool(tag))
			tag = state.national_definitions.rebel_id;

		culture::flag_type ft = culture::flag_type::default_flag;
		if(gov) {
			auto id = state.world.national_identity_get_government_flag_type(tag, gov);
			if(id != 0)
				ft = culture::flag_type(id - 1);
			else
				ft = culture::flag_type(state.world.government_type_get_flag(gov));
		}
		flag_texture_handle = ogl::get_flag_handle(state, tag, ft);
	}

	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		if(!visible)
			return;

		dcon::gfx_object_id gid;
		if(base_data.get_element_type() == element_type::image) {
			gid = base_data.data.image.gfx_object;
		} else if(base_data.get_element_type() == element_type::button) {
			gid = base_data.data.button.button_image;
		}
		if(gid && flag_texture_handle > 0) {
			auto& gfx_def = state.ui_defs.gfx[gid];
			if(gfx_def.type_dependent) {
				auto mask_handle = ogl::get_texture_handle(state, dcon::texture_id(gfx_def.type_dependent - 1), true);
				auto& mask_tex = state.open_gl.asset_textures[dcon::texture_id(gfx_def.type_dependent - 1)];
				ogl::render_masked_rect(state, get_color_modification(this == state.ui_state.under_mouse, disabled, interactable),
					float(x) + float(base_data.size.x - mask_tex.size_x) * 0.5f,
					float(y) + float(base_data.size.y - mask_tex.size_y) * 0.5f,
					float(mask_tex.size_x),
					float(mask_tex.size_y),
					flag_texture_handle, mask_handle, base_data.get_rotation(), gfx_def.is_vertically_flipped(),
					false);
			} else {
				ogl::render_textured_rect(state, get_color_modification(this == state.ui_state.under_mouse, disabled, interactable),
					float(x), float(y), float(base_data.size.x), float(base_data.size.y), flag_texture_handle, base_data.get_rotation(),
					gfx_def.is_vertically_flipped(),
					false);
			}
		}
		image_element_base::render(state, x, y);
	}
};

class save_name : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		save_item* i = retrieve< save_item*>(state, parent);
		if(i->is_new_game) {
			set_text(state, text::produce_simple_string(state, "fe_new_game"));
		} else if(i->is_bookmark()) {
			set_text(state, text::produce_simple_string(state, i->name));
		} else {
			auto name = text::get_name(state, state.world.national_identity_get_nation_from_identity_holder(i->save_flag));
			if(auto gov_name = state.world.national_identity_get_government_name(i->save_flag, i->as_gov); state.key_is_localized(gov_name)) {
				name = gov_name;
			}
			set_text(state, text::produce_simple_string(state, name));
		}
	}
};

class save_date : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		save_item* i = retrieve< save_item*>(state, parent);
		set_text(state, text::date_to_string(state, i->save_date));
	}
};

class save_game_item : public listbox_row_element_base<std::shared_ptr<save_item>> {
public:
	void on_create(sys::state& state) noexcept override {
		listbox_row_element_base<std::shared_ptr<save_item>>::on_create(state);
		base_data.position.x += 9; // Nudge
		base_data.position.y += 7; // Nudge
	}

	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "save_game") {
			return make_element_by_type<select_save_game>(state, id);
		} else if(name == "shield") {
			return make_element_by_type<save_flag>(state, id);
		} else if(name == "title") {
			return make_element_by_type<save_name>(state, id);
		} else if(name == "date") {
			return make_element_by_type<save_date>(state, id);
		}
		return nullptr;
	}

	message_result get(sys::state& state, Cyto::Any& payload) noexcept  override {
		if(payload.holds_type<save_item*>()) {
			payload.emplace<save_item*>(content.get());
			return message_result::consumed;
		}
		return listbox_row_element_base<std::shared_ptr<save_item>>::get(state, payload);
	}
};

class saves_listbox : public listbox_element_base<save_game_item, std::shared_ptr<save_item>> {
protected:
	std::string_view get_row_element_name() override {
		return "alice_savegameentry";
	}

	void update_save_list(sys::state& state) noexcept {
		row_contents.clear();
		// the first list is made before anything is loaded: what the scenario starts with, not the earliest date a mod knows
		static sys::date const new_game_date = state.current_date;
		row_contents.push_back(std::make_shared<save_item>(save_item{ NATIVE(""), 0, new_game_date, dcon::national_identity_id{ }, dcon::government_type_id{ }, true, std::string("") }));

		auto sdir = simple_fs::get_or_create_save_game_directory();
		for(auto& f : simple_fs::list_files(sdir, NATIVE(".bin"))) {
			auto of = simple_fs::open_file(f);
			if(of) {
				auto content = simple_fs::view_contents(*of);
				sys::save_header h;
				if(content.file_size > sys::sizeof_save_header(h))
					sys::read_save_header(reinterpret_cast<uint8_t const*>(content.data), h);
				bool const same_as_new_game = simple_fs::get_file_name(f).starts_with(NATIVE("bookmark_")) && h.d == new_game_date;
				if(!same_as_new_game && h.checksum.is_equal(state.scenario_checksum)) {
					row_contents.push_back(std::make_shared<save_item>(save_item{ simple_fs::get_file_name(f), h.timestamp, h.d, h.tag, h.cgov, false, std::string(h.save_name) }));
				}
			}
		}

		std::sort(row_contents.begin() + 1, row_contents.end(), [](std::shared_ptr<save_item> const& a, std::shared_ptr<save_item> const& b) {
			if(a->is_bookmark() != b->is_bookmark())
				return a->is_bookmark();
			return a->timestamp > b->timestamp;
		});

		update(state);
	}

public:
	void on_create(sys::state& state) noexcept override {
		base_data.size.x -= 20; //nudge
		base_data.size.y += base_data.position.y;
		base_data.position.y = 0;
		listbox_element_base<save_game_item, std::shared_ptr<save_item>>::on_create(state);
		update_save_list(state);
	}

	void on_update(sys::state& state) noexcept override {
		if(state.save_list_updated.load(std::memory_order::acquire) == true) {
			state.save_list_updated.store(false, std::memory_order::release); // acknowledge update
			update_save_list(state);
		}
	}
};

class saves_window : public window_element_base {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "save_games_list") {
			return make_element_by_type<saves_listbox>(state, id);
		}
		return nullptr;
	}
};

class pick_nation_button : public button_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		auto n = retrieve<dcon::nation_id>(state, parent);
		if(state.network_mode == sys::network_mode_type::single_player) {
			disabled = n == state.local_player_nation;
		} else {
			// Prevent (via UI) the player from selecting a nation already selected by someone
			disabled = !command::can_notify_player_picks_nation(state, state.local_player_nation, n);
		}
	}

	void button_action(sys::state& state) noexcept override {
		auto n = retrieve<dcon::nation_id>(state, parent);
		if(state.network_mode == sys::network_mode_type::single_player) {
			state.local_player_nation = n;
			state.world.nation_set_is_player_controlled(n, true);
			state.ui_state.nation_picker->impl_on_update(state);
		} else {
			command::notify_player_picks_nation(state, state.local_player_nation, n);
		}
	}
};

class playable_nations_item : public listbox_row_element_base<dcon::nation_id> {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "playable_countries_button") {
			auto ptr = make_element_by_type<pick_nation_button>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 0; // Nudge
			return ptr;
		} else if(name == "playable_countries_flag") {
			auto ptr = make_element_by_type<flag_button>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 1; // Nudge
			return ptr;
		} else if(name == "country_name") {
			auto ptr = make_element_by_type<generic_name_text<dcon::nation_id>>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 5; // Nudge
			return ptr;
		} else if(name == "prestige_rank") {
			auto ptr = make_element_by_type<nation_prestige_rank_text>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 5; // Nudge
			return ptr;
		} else if(name == "industry_rank") {
			auto ptr = make_element_by_type<nation_industry_rank_text>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 5; // Nudge
			return ptr;
		} else if(name == "military_rank") {
			auto ptr = make_element_by_type<nation_military_rank_text>(state, id);
			ptr->base_data.position.x += 9; // Nudge
			ptr->base_data.position.y = 5; // Nudge
			return ptr;
		}
		return nullptr;
	}
};

enum class picker_sort {
	name, mil_rank, indust_rank, p_rank
};

class playable_nations_lb : public listbox_element_base<playable_nations_item, dcon::nation_id> {
protected:
	std::string_view get_row_element_name() override {
		return "playable_countries_list_item";
	}

public:
	void on_update(sys::state& state) noexcept override {
		row_contents.clear();
		for(auto n : state.world.in_nation) {
			if(n.get_owned_province_count() > 0)
				row_contents.push_back(n);
		}
		auto s = retrieve<picker_sort>(state, parent);
		switch(s) {
		case picker_sort::name:
			std::sort(row_contents.begin(), row_contents.end(), [&](dcon::nation_id a, dcon::nation_id b) {
				return text::get_name_as_string(state, fatten(state.world, a)) < text::get_name_as_string(state, fatten(state.world, b));
			});
			break;
		case picker_sort::mil_rank:
			std::sort(row_contents.begin(), row_contents.end(), [&](dcon::nation_id a, dcon::nation_id b) {
				return state.world.nation_get_military_rank(a) < state.world.nation_get_military_rank(b);
			});
			break;
		case picker_sort::indust_rank:
			std::sort(row_contents.begin(), row_contents.end(), [&](dcon::nation_id a, dcon::nation_id b) {
				return state.world.nation_get_industrial_rank(a) < state.world.nation_get_industrial_rank(b);
			});
			break;
		case picker_sort::p_rank:
			std::sort(row_contents.begin(), row_contents.end(), [&](dcon::nation_id a, dcon::nation_id b) {
				return state.world.nation_get_prestige_rank(a) < state.world.nation_get_prestige_rank(b);
			});
			break;
		default:
			break;
		}
		update(state);
	}
};

template< picker_sort stype>
class playable_nations_sort_button : public button_element_base {
	void button_action(sys::state& state) noexcept override {
		send(state, parent, element_selection_wrapper<picker_sort>{stype});
	}
};

class playable_nations_window : public window_element_base {
	picker_sort sort_order = picker_sort::name;
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "lobby_sort_countryname") {
			auto ptr = make_element_by_type<playable_nations_sort_button<picker_sort::name>>(state, id);
			ptr->base_data.position.y += 1; // Nudge
			return ptr;
		} else if(name == "lobby_sort_prestige") {
			return make_element_by_type<playable_nations_sort_button<picker_sort::p_rank>>(state, id);
		} else if(name == "lobby_sort_industry") {
			return make_element_by_type<playable_nations_sort_button<picker_sort::indust_rank>>(state, id);
		} else if(name == "lobby_sort_military") {
			return make_element_by_type<playable_nations_sort_button<picker_sort::mil_rank>>(state, id);
		} else if(name == "playable_countries_list") {
			return make_element_by_type<playable_nations_lb>(state, id);
		}
		return nullptr;
	}

	message_result get(sys::state& state, Cyto::Any& payload) noexcept  override {
		if(payload.holds_type<picker_sort>()) {
			payload.emplace<picker_sort>(sort_order);
			return message_result::consumed;
		} else if(payload.holds_type<element_selection_wrapper<picker_sort>>()) {
			auto v = any_cast<element_selection_wrapper<picker_sort>>(payload);
			sort_order = v.data;
			impl_on_update(state);
			return message_result::consumed;
		}
		return window_element_base::get(state, payload);
	}
};

class date_label : public simple_text_element_base {
	int32_t shown_year = -1;
	void show(sys::state& state) noexcept {
		text::substitution_map m;
		auto myd = state.current_date.to_ymd(state.start_date);
		shown_year = myd.year;
		text::add_to_substitution_map(m, text::variable_type::year, int64_t(myd.year));
		set_text(state, text::resolve_string_substitution(state, "world_year", m));
	}
public:
	// the definition's own text, FE_SELECTED_SCENARIO, is only a placeholder
	void on_create(sys::state& state) noexcept override {
		simple_text_element_base::on_create(state);
		show(state);
	}
	void on_reset_text(sys::state& state) noexcept override {
		show(state);
	}
	void on_update(sys::state& state) noexcept override {
		show(state);
	}
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		if(state.current_date.to_ymd(state.start_date).year != shown_year)
			show(state);
		simple_text_element_base::render(state, x, y);
	}
};


class start_game_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		if(state.network_mode == sys::network_mode_type::client) {
			//clients cant start the game, only tell that they're "ready"
			// ...unless nobody else is there to do it
			if(state.network_state.remote_is_dedicated)
				command::notify_start_game(state, state.local_player_nation);
		} else {
			if(auto cap = state.world.nation_get_capital(state.local_player_nation); cap) {
				if(state.map_state.get_zoom() < map::zoom_very_close)
					state.map_state.zoom = map::zoom_very_close;
				state.map_state.center_map_on_province(state, cap);
			}
			command::notify_start_game(state, state.local_player_nation);
		}
	}

	void on_update(sys::state& state) noexcept override {
		disabled = !bool(state.local_player_nation);
		if(state.network_mode == sys::network_mode_type::client) {
			if(state.network_state.save_stream) { //in the middle of a save stream
				disabled = true;
			} else {
				if(!state.session_host_checksum.is_equal(state.get_save_checksum())) { //can't start if checksum doesn't match
					disabled = true;
				}
			}
		}
	}

	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		if(state.network_mode == sys::network_mode_type::host) {
			bool old_disabled = disabled;
			for(auto const& client : state.network_state.clients) {
				if(client.is_active()) {
					disabled = disabled || !client.send_buffer.empty();
				}
			}
			button_element_base::render(state, x, y);
			disabled = old_disabled;
		} else if(state.network_mode == sys::network_mode_type::client) {
			if(state.network_state.save_stream) {
				set_button_text(state, text::format_percentage(float(state.network_state.recv_count) / float(state.network_state.save_data.size())));
			} else {
				set_button_text(state, state.network_state.remote_is_dedicated ? std::string("Start game") : text::produce_simple_string(state, "ready"));
			}
			button_element_base::render(state, x, y);
		} else {
			button_element_base::render(state, x, y);
		}
	}

	tooltip_behavior has_tooltip(sys::state& state) noexcept override {
		return tooltip_behavior::variable_tooltip;
	}

	void update_tooltip(sys::state& state, int32_t x, int32_t y, text::columnar_layout& contents) noexcept override {
		if(state.network_mode == sys::network_mode_type::client) {
			auto box = text::open_layout_box(contents, 0);
			if(state.network_state.save_stream) {
				text::localised_format_box(state, contents, box, std::string_view("alice_play_save_stream"));
			} else if(!state.session_host_checksum.is_equal(state.get_save_checksum())) {
				text::localised_format_box(state, contents, box, std::string_view("alice_play_checksum_host"));
			}
			for(auto const& client : state.network_state.clients) {
				if(client.is_active()) {
					if(!client.send_buffer.empty()) {
						text::substitution_map sub;
						text::add_to_substitution_map(sub, text::variable_type::playername, client.playing_as);
						text::localised_format_box(state, contents, box, std::string_view("alice_play_pending_client"), sub);
					}
				}
			}
			text::close_layout_box(contents, box);
		}
	}
};

class quit_game_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		window::close_window(state);
	}
};

// The country picker is reached from the custom startup frontend.  Its Back
// control should return to that frontend, while unrelated quit buttons keep
// their normal behavior.
class return_to_startup_frontend_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		if(state.network_mode != sys::network_mode_type::single_player) {
			leave_multiplayer(state);
		} else if(state.ui_state.startup_frontend) {
			state.ui_state.startup_frontend->set_visible(state, true);
			state.map_state.map_data.update_fog_of_war(state);
		}
	}
};

class multiplayer_status_text : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		auto n = retrieve<dcon::nation_id>(state, parent);
		if(state.network_mode == sys::network_mode_type::host) {
			// on render
		} else {
			set_text(state, text::produce_simple_string(state, "ready"));
		}
	}
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		auto n = retrieve<dcon::nation_id>(state, parent);
		if(state.network_mode == sys::network_mode_type::host) {
			set_text(state, text::produce_simple_string(state, "ready")); // default
			if(state.network_state.is_new_game == false) {
				for(auto const& c : state.network_state.clients) {
					if(c.is_active() && c.playing_as == n) {
						auto completed = c.total_sent_bytes - c.save_stream_offset;
						auto total = c.save_stream_size;
						if(total > 0.f) {
							float progress = float(completed) / float(total);
							if(progress < 1.f) {
								text::substitution_map sub{};
								text::add_to_substitution_map(sub, text::variable_type::value, text::fp_percentage_one_place{ progress });
								set_text(state, text::produce_simple_string(state, text::resolve_string_substitution(state, "alice_status_stream", sub)));
							}
						}
						break;
					}
				}
			}
		}
		simple_text_element_base::render(state, x, y);
	}
};

class number_of_players_text : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		int32_t count = 0;
		if(state.network_mode == sys::network_mode_type::single_player) {
			count = 1;
		} else {
			state.world.for_each_nation([&](dcon::nation_id n) {
				if(state.world.nation_get_is_player_controlled(n))
					count++;
			});
		}

		text::substitution_map sub{};
		text::add_to_substitution_map(sub, text::variable_type::num, count);
		set_text(state, text::resolve_string_substitution(state, "fe_num_players", sub));
	}
};

class nation_picker_multiplayer_entry : public listbox_row_element_base<dcon::nation_id> {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "player_shield") {
			auto ptr = make_element_by_type<flag_button>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else if(name == "name") {
			auto ptr = make_element_by_type<player_name_text>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else if(name == "save_progress") {
			auto ptr = make_element_by_type<multiplayer_status_text>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else if(name == "button_kick") {
			auto ptr = make_element_by_type<player_kick_button>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else if(name == "button_ban") {
			auto ptr = make_element_by_type<player_ban_button>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else if(name == "frontend_player_entry") {
			auto ptr = make_element_by_type<image_element_base>(state, id);
			ptr->base_data.position.x += 10; // Nudge
			ptr->base_data.position.y += 7; // Nudge
			return ptr;
		} else {
			return nullptr;
		}
	}
};

class nation_picker_multiplayer_listbox : public listbox_element_base<nation_picker_multiplayer_entry, dcon::nation_id> {
protected:
	std::string_view get_row_element_name() override {
		return "multiplayer_entry_server";
	}
public:
	void on_update(sys::state& state) noexcept override {
		row_contents.clear();
		if(state.network_mode == sys::network_mode_type::single_player) {
			row_contents.push_back(state.local_player_nation);
		} else {
			state.world.for_each_nation([&](dcon::nation_id n) {
				if(state.world.nation_get_is_player_controlled(n))
					row_contents.push_back(n);
			});
		}
		update(state);
	}
};

class nation_picker_multiplayer_window : public window_element_base {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "multiplayer_list") {
			return make_element_by_type<nation_picker_multiplayer_listbox>(state, id);
		} else if(name == "checksum") {
			return make_element_by_type<simple_text_element_base>(state, id);
		} else if(name == "num_players") {
			return make_element_by_type<number_of_players_text>(state, id);
		}
		return nullptr;
	}
};

class nation_alice_readme_text : public scrollable_text {
	void populate_layout(sys::state& state, text::endless_layout& contents) noexcept {
		text::add_line(state, contents, "alice_readme");
		text::add_line_break_to_layout(state, contents);
		text::add_line(state, contents, "gc_desc");
	}
public:
	void on_reset_text(sys::state& state) noexcept override {
		auto container = text::create_endless_layout(state, delegate->internal_layout,
		text::layout_parameters{ 0, 0, static_cast<int16_t>(base_data.size.x), static_cast<int16_t>(base_data.size.y),
			base_data.data.text.font_handle, 0, text::alignment::left,
			text::is_black_from_font_id(base_data.data.text.font_handle) ? text::text_color::black : text::text_color::white,
			false });
		populate_layout(state, container);
		calibrate_scrollbar(state);
	}
	void on_create(sys::state& state) noexcept override {
		scrollable_text::on_create(state);
		on_reset_text(state);
	}
};

class nation_picker_container : public window_element_base {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "frontend_chat_bg") {
			return make_element_by_type<image_element_base>(state, id);
		} else if(name == "lobby_chat_edit") {
			return make_element_by_type<invisible_element>(state, id);
		} else if(name == "newgame_tab") {
			return make_element_by_type<invisible_element>(state, id);
		} else if(name == "savedgame_tab") {
			return make_element_by_type<invisible_element>(state, id);
		} else if(name == "year_label") {
			return make_element_by_type<date_label>(state, id);
		} else if(name == "multiplayer") {
			return make_element_by_type<nation_picker_multiplayer_window>(state, id);
		} else if(name == "singleplayer") {
			return make_element_by_type<nation_details_window>(state, id);
		} else if(name == "save_games") {
			return make_element_by_type<saves_window>(state, id);
		} else if(name == "bookmarks") {
			return make_element_by_type<invisible_element>(state, id);
		} else if(name == "playable_countries_window") {
			return make_element_by_type<playable_nations_window>(state, id);
		} else if(name == "back_button") {
			return make_element_by_type<return_to_startup_frontend_button>(state, id);
		} else if(name == "play_button") {
			return make_element_by_type<start_game_button>(state, id);
		} else if(name == "chatlog") {
			auto ptr = make_element_by_type<nation_alice_readme_text>(state, state.ui_state.defs_by_name.find(state.lookup_key("alice_readme_text"))->second.definition);
			add_child_to_front(std::move(ptr));
			return make_element_by_type<invisible_element>(state, id);
		}
		return nullptr;
	}

	message_result get(sys::state& state, Cyto::Any& payload) noexcept  override {
		if(payload.holds_type<dcon::nation_id>()) {
			payload.emplace<dcon::nation_id>(state.local_player_nation);
			return message_result::consumed;
		}
		return window_element_base::get(state, payload);
	}
};

}
