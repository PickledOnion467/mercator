#pragma once
#include <array>
#include <chrono>

namespace extension {
// Speeds 1–4 schedule whole days by elapsed time. The module owns all state changes.
struct preview_clock {
	using duration = std::chrono::microseconds;
	static constexpr std::array periods{1000000, 500000, 250000, 125000};
	static constexpr unsigned max_speed = unsigned(periods.size()) + 1;
	static constexpr unsigned fast_days_per_update = 8;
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
		if(speed == max_speed) {
			// Skip the timer while yielding regularly to window input and rendering.
			for(unsigned day = 0; day < fast_days_per_update; ++day) {
				if(advance()) continue;
				pause(true);
				break;
			}
			return true;
		}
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
