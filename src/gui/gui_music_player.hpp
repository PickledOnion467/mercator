#pragma once

#include "gui_element_types.hpp"
#include "gui_main_menu.hpp"
#include "sound.hpp"

// The strip in the upper right corner (previous, pause, next, list) and the window with all tracks.
namespace ui {

inline std::string music_time(int32_t seconds) {
	auto s = std::to_string(seconds % 60);
	return std::to_string(seconds / 60) + (s.size() == 1 ? ":0" : ":") + s;
}

// shows something that changes while nothing else in the game does
class music_live_text : public simple_text_element_base {
	std::string shown;
public:
	virtual std::string current(sys::state& state) noexcept = 0;
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		auto now = current(state);
		if(now != shown) {
			shown = now;
			set_text(state, now);
		}
		simple_text_element_base::render(state, x, y);
	}
};
class music_track_text : public music_live_text {
	std::string current(sys::state& state) noexcept override {
		return sound::track_title(state, sound::current_track(state));
	}
};
class music_position_text : public music_live_text {
	std::string current(sys::state& state) noexcept override {
		return sound::current_track(state) == -1 ? std::string{} : music_time(sound::track_position(state));
	}
};
class music_length_text : public music_live_text {
	std::string current(sys::state& state) noexcept override {
		return sound::current_track(state) == -1 ? std::string{} : music_time(sound::track_length(state, sound::current_track(state)));
	}
};

template<int32_t Kind> // 0 previous, 1 next, 2 pause
class music_control_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		if(Kind == 0)
			sound::play_previous_track(state);
		else if(Kind == 1)
			sound::play_new_track(state);
		else if(sound::current_track(state) == -1)
			sound::start_music(state, state.user_settings.master_volume * state.user_settings.music_volume);
		else
			sound::set_music_paused(state, !sound::is_music_paused(state));
	}
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		if(Kind == 2)
			frame = sound::is_music_paused(state) || sound::current_track(state) == -1 ? 1 : 0;
		button_element_base::render(state, x, y);
	}
};

class music_entry_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		sound::play_track(state, retrieve<int32_t>(state, parent));
	}
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		frame = sound::current_track(state) == retrieve<int32_t>(state, parent) ? 1 : 0;
		button_element_base::render(state, x, y);
	}
};
class music_entry_title : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		set_text(state, sound::track_title(state, retrieve<int32_t>(state, parent)));
	}
};
class music_entry_length : public simple_text_element_base {
public:
	void on_update(sys::state& state) noexcept override {
		set_text(state, music_time(sound::track_length(state, retrieve<int32_t>(state, parent))));
	}
};
class music_entry : public listbox_row_element_base<int32_t> {
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "row")
			return make_element_by_type<music_entry_button>(state, id);
		if(name == "title")
			return make_element_by_type<music_entry_title>(state, id);
		if(name == "length")
			return make_element_by_type<music_entry_length>(state, id);
		return nullptr;
	}
};
class music_listbox : public listbox_element_base<music_entry, int32_t> {
protected:
	std::string_view get_row_element_name() override {
		return "alice_music_entry";
	}
public:
	void on_update(sys::state& state) noexcept override {
		if(int32_t(row_contents.size()) != sound::track_count(state)) {
			row_contents.clear();
			for(int32_t i = 0; i < sound::track_count(state); ++i)
				row_contents.push_back(i);
			update(state);
		}
	}
};

// what is kept from one start to the next
inline void save_music_choices(sys::state& state, bool hidden) {
	std::string text = std::string(hidden ? "hidden" : "shown") + (sound::is_music_shuffled(state) ? " shuffled" : " ordered");
	simple_fs::write_file(simple_fs::get_or_create_settings_directory(), NATIVE("music_player.txt"), text.data(), uint32_t(text.size()));
}
inline bool music_hidden = false;

class music_shuffle_button : public button_element_base {
public:
	void button_action(sys::state& state) noexcept override {
		sound::set_music_shuffled(state, !sound::is_music_shuffled(state));
		save_music_choices(state, music_hidden);
	}
	void render(sys::state& state, int32_t x, int32_t y) noexcept override {
		frame = sound::is_music_shuffled(state) ? 0 : 1;
		button_element_base::render(state, x, y);
	}
};

class music_base_window : public window_element_base {
protected:
	// previous, pause, next and shuffle in a row
	void add_shuffle(sys::state& state, int16_t x, int16_t y, int16_t step) {
		for(auto const* name : { "previous", "pause", "next" }) {
			if(auto* c = get_child_by_name(state, name)) {
				c->base_data.position.x = x;
				x += step;
			}
		}
		if(auto ptr = make_element_by_type<music_shuffle_button>(state, "alice_music_shuffle_button")) {
			ptr->base_data.position = xy_pair{ x, y };
			add_child_to_front(std::move(ptr));
		}
	}
public:
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "track")
			return make_element_by_type<music_track_text>(state, id);
		if(name == "time")
			return make_element_by_type<music_position_text>(state, id);
		if(name == "length")
			return make_element_by_type<music_length_text>(state, id);
		if(name == "previous")
			return make_element_by_type<music_control_button<0>>(state, id);
		if(name == "next")
			return make_element_by_type<music_control_button<1>>(state, id);
		if(name == "pause")
			return make_element_by_type<music_control_button<2>>(state, id);
		return nullptr;
	}
};
class music_window : public music_base_window {
public:
	void on_create(sys::state& state) noexcept override {
		music_base_window::on_create(state);
		add_shuffle(state, 117, 36, 33);
	}
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "background") {
			auto ptr = make_element_by_type<draggable_target>(state, id);
			ptr->base_data.size = base_data.size;
			return ptr;
		}
		if(name == "close_button")
			return make_element_by_type<generic_close_button>(state, id);
		if(name == "volume")
			return make_element_by_type<music_volume>(state, id);
		if(name == "tracks")
			return make_element_by_type<music_listbox>(state, id);
		return music_base_window::make_child(state, name, id);
	}
};
class music_strip : public music_base_window {
	class list_button : public button_element_base {
	public:
		element_base* window = nullptr;
		void button_action(sys::state& state) noexcept override {
			if(!window) {
				auto ptr = make_element_by_type<music_window>(state, "alice_music_window");
				window = ptr.get();
				state.ui_state.root->add_child_to_front(std::move(ptr));
				window->impl_on_update(state);
			} else {
				window->set_visible(state, !window->is_visible());
				state.ui_state.root->move_child_to_front(window);
			}
		}
	};
	class hide_button : public button_element_base {
	public:
		void button_action(sys::state& state) noexcept override {
			static_cast<music_strip*>(parent)->hide(state, !music_hidden);
			save_music_choices(state, music_hidden);
		}
	};
	list_button* list = nullptr;
	element_base* show = nullptr;

	// all that stays is a small button to bring it back
	void hide(sys::state& state, bool hidden) {
		music_hidden = hidden;
		for(auto& c : children)
			c->set_visible(state, (c.get() == show) == hidden);
		if(hidden && list && list->window)
			list->window->set_visible(state, false);
	}
public:
	void on_create(sys::state& state) noexcept override {
		music_base_window::on_create(state);
		add_shuffle(state, 56, 27, 30);
		if(auto* track = get_child_by_name(state, "track"))
			track->base_data.position.x = 2; // centred between the edge and the button
		if(auto ptr = make_element_by_type<hide_button>(state, "alice_music_hide_button")) {
			ptr->base_data.position = xy_pair{ 232, 2 };
			add_child_to_front(std::move(ptr));
		}
		if(auto ptr = make_element_by_type<hide_button>(state, "alice_music_show_button")) {
			ptr->base_data.position = xy_pair{ 232, 2 };
			show = ptr.get();
			add_child_to_front(std::move(ptr));
		}
		if(auto f = simple_fs::open_file(simple_fs::get_or_create_settings_directory(), NATIVE("music_player.txt")); f) {
			auto const content = simple_fs::view_contents(*f);
			std::string const text(content.data, content.file_size);
			sound::set_music_shuffled(state, text.find("ordered") == std::string::npos);
			music_hidden = text.find("hidden") != std::string::npos;
		}
		if(show)
			hide(state, music_hidden);
	}
	std::unique_ptr<element_base> make_child(sys::state& state, std::string_view name, dcon::gui_def_id id) noexcept override {
		if(name == "background")
			return make_element_by_type<opaque_element_base>(state, id);
		if(name == "list") {
			auto ptr = make_element_by_type<list_button>(state, id);
			list = ptr.get();
			ptr->base_data.position.x = 178;
			return ptr;
		}
		return music_base_window::make_child(state, name, id);
	}
};

} // namespace ui
