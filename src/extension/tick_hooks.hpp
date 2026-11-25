#pragma once
#include <cstddef>
#include <cstdint>

namespace sys {
struct state;
}

// Daily simulation work added from outside of state::single_game_tick.
//
// Rules:
//  - register before the simulation starts, in the same order on every computer of a multiplayer game
//  - hooks run one after another, on the simulation thread, in the order of registration
//  - change saved state only; take randomness from rng::get_random, never from time or addresses
// Without hooks the cost is one comparison per phase and day. Nothing is allocated.
namespace extension {

enum class tick_phase : uint8_t {
	before_update, // the date has advanced, nothing else has been updated yet
	after_update,  // all state has been updated
	count
};

using tick_function = void (*)(sys::state& state, void* context);

class tick_hooks {
public:
	static constexpr size_t capacity = 16;

	// false when the phase is full or the function is missing
	bool add(tick_phase phase, tick_function function, void* context = nullptr) {
		auto& list = phases[size_t(phase)];
		if(!function || list.size == capacity)
			return false;
		list.entries[list.size++] = entry{ function, context };
		return true;
	}
	void run(tick_phase phase, sys::state& state) const {
		auto const& list = phases[size_t(phase)];
		for(size_t i = 0; i < list.size; ++i)
			list.entries[i].function(state, list.entries[i].context);
	}
	size_t size(tick_phase phase) const {
		return phases[size_t(phase)].size;
	}

private:
	struct entry {
		tick_function function = nullptr;
		void* context = nullptr;
	};
	struct entry_list {
		entry entries[capacity];
		size_t size = 0;
	};
	entry_list phases[size_t(tick_phase::count)];
};

} // namespace extension
