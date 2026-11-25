#pragma once
#include <array>
#include <chrono>

namespace extension {
// Elapsed time only schedules whole days. The module owns all state changes.
struct preview_clock {
	using duration = std::chrono::microseconds;
	static constexpr std::array periods{1000000, 500000, 250000, 125000};
	unsigned speed = 1;
	bool running = false;
	duration elapsed{};

	void pause(bool paused) {
		running = !paused;
		elapsed = duration::zero();
	}
	void set_speed(unsigned value) {
		speed = value;
		elapsed = duration::zero();
	}
	template<class Advance>
	bool update(duration delta, Advance advance) {
		if(!running) return false;
		elapsed += delta;
		const duration period(periods.at(speed - 1));
		bool changed = false;
		while(elapsed >= period) {
			if(!advance()) {
				pause(true);
				return true;
			}
			elapsed -= period;
			changed = true;
		}
		return changed;
	}
};
}
