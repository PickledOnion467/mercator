#pragma once
#include <array>
#include <chrono>
#include <map>
#include <mutex>
#include <string>

// MERCATOR_CLOCK_PROFILE=<days>: time each step of the day (update_calendar) over that many days after the start.
struct preview_clock_profile {
	static inline bool on = false;
	static inline std::map<std::string, double> ms;
	static inline std::mutex ms_mutex; // the simulation thread and the interface thread both time their steps
	char const* name;
	std::chrono::steady_clock::time_point begin;
	explicit preview_clock_profile(char const* n) : name(n), begin(on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {}
	~preview_clock_profile() {
		if(!on) return;
		const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		std::lock_guard lock(ms_mutex);
		ms[name] += elapsed;
	}
};

namespace extension {
// Speeds 1–4 schedule whole days by elapsed time; speed 5 runs as many days as fit a frame budget. The module owns all
// state changes. Either way a frame runs at most what it can afford: at speeds 1–4 one day, with any backlog dropped (a
// slow day, such as the first of the month, slows the game rather than queueing more days behind it); at speed 5 days
// until fast_budget has passed, at least one. This is Mercator's scheduling, not an EU4 rule.
struct preview_clock {
	using duration = std::chrono::microseconds;
	static constexpr std::array periods{1000000, 500000, 250000, 125000};
	static constexpr unsigned max_speed = unsigned(periods.size()) + 1;
	static constexpr unsigned fast_days_per_update = 8;
	static constexpr std::chrono::milliseconds fast_budget{25};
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
			const auto batch_start = std::chrono::steady_clock::now();
			for(unsigned day = 0; day < fast_days_per_update; ++day) {
				if(!advance()) {
					pause(true);
					break;
				}
				if(std::chrono::steady_clock::now() - batch_start >= fast_budget) break;
			}
			return true;
		}
		elapsed += delta;
		const duration period(periods.at(speed - 1));
		if(elapsed < period) return false;
		if(!advance()) {
			pause(true);
			return true;
		}
		elapsed = std::min(elapsed - period, period - duration(1));
		return true;
	}
};
}
