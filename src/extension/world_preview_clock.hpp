#pragma once
#include <array>
#include <chrono>
#include <map>
#include <string>

// MERCATOR_CLOCK_PROFILE=<days>: time each step of the day (update_calendar) over that many days after the start.
struct preview_clock_profile {
	static inline bool on = false;
	static inline std::map<std::string, double> ms;
	char const* name;
	std::chrono::steady_clock::time_point begin;
	explicit preview_clock_profile(char const* n) : name(n), begin(on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {}
	~preview_clock_profile() { if(on) ms[name] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count(); }
};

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
