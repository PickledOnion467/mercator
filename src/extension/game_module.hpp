#pragma once
#include "date_interface.hpp"
#include "tick_hooks.hpp"

// The boundary between the engine and a game module. Include after system_state.hpp.
//
// A module fills sys::state through `load` and adds its daily work through `add_hooks`. It is not given a parser: how it
// reads its files is its own business. It runs through advance_module_day, not through state::single_game_tick, which
// is the Victoria II schedule and needs Victoria II definitions.
namespace extension {

struct game_module {
	char const* id = nullptr;
	sys::year_month_day start{};
	sys::year_month_day end{};
	// creates the objects of the world; false stops the start
	bool (*load)(sys::state& state, void* context) = nullptr;
	// false stops the start (for example when tick_hooks are full); may be missing
	bool (*add_hooks)(sys::state& state, void* context) = nullptr;
	void* context = nullptr;
};

// sys::date counts days in 16 bits, so a module cannot cover more than this
inline constexpr int32_t max_module_days = 1000 * 366; // a thousand years (sys::date is 32 bits)

enum class schedule : uint8_t { daily, monthly, yearly };

inline bool is_due(schedule s, sys::year_month_day const& day) {
	switch(s) {
	case schedule::daily:
		return true;
	case schedule::monthly:
		return day.day == 1;
	case schedule::yearly:
		return day.day == 1 && day.month == 1;
	}
	return false;
}

template<typename state_type>
bool start_module(state_type& state, game_module const& module) {
	auto const days = sys::days_difference(module.start, module.end);
	if(!module.id || !module.load || days <= 0 || days > max_module_days)
		return false;
	state.start_date = sys::absolute_time_point(module.start);
	state.end_date = sys::absolute_time_point(module.end);
	state.current_date = sys::date(module.start, state.start_date);
	if(!module.load(state, module.context))
		return false;
	return !module.add_hooks || module.add_hooks(state, module.context);
}

// false when the end of the module's period has been reached; nothing changes then
template<typename state_type>
bool advance_module_day(state_type& state) {
	auto const next = state.current_date + 1;
	if(!sys::is_playable_date(next, state.start_date, state.end_date))
		return false;
	state.current_date = next;
	state.tick_hooks.run(tick_phase::before_update, state);
	state.tick_hooks.run(tick_phase::after_update, state);
	return true;
}

} // namespace extension
