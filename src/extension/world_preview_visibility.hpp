#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "world_preview_clock.hpp"

namespace extension {
enum class preview_visibility : uint8_t { visible, unobserved, unexplored };

class preview_visibility_state {
	struct channels {
		uint8_t from_terra = 0, from_fog = 0, to_terra = 0, to_fog = 0;
	};
	static_assert(sizeof(channels) == 4);
	std::vector<channels> provinces;
	preview_clock::duration elapsed{}, duration{};
	unsigned observer = 0;
	bool source_hidden = false, target_hidden = false;

public:
	float weight() const {
		if(elapsed >= duration) return 1.f;
		const float at = float(elapsed.count()) / float(duration.count());
		return at * at * (3.f - 2.f * at);
	}

	void advance(preview_clock::duration delta) {
		elapsed += std::clamp(delta, preview_clock::duration::zero(), duration - elapsed);
	}

	void clear() {
		observer = 0;
		provinces.clear();
		duration = elapsed = {};
		source_hidden = target_hidden = false;
	}

	// Each submitted palette belongs to one renderer-local observer. A view
	// change starts with the new palette immediately.
	bool update(unsigned next_observer, std::span<const preview_visibility> snapshot, preview_clock::duration fade) {
		for(const auto value : snapshot)
			if(value > preview_visibility::unexplored) throw std::invalid_argument("Invalid province visibility");
		const bool same_view = next_observer == observer && snapshot.size() == provinces.size();
		const auto target = [](preview_visibility value) -> std::pair<uint8_t, uint8_t> {
			return {value == preview_visibility::unexplored ? 255 : 0, value == preview_visibility::unobserved ? 255 : 0};
		};
		if(same_view) {
			bool unchanged = true;
			for(size_t i = 1; i < snapshot.size() && unchanged; ++i) {
				const auto [terra, fog] = target(snapshot[i]);
				unchanged = provinces[i].to_terra == terra && provinces[i].to_fog == fog;
			}
			if(unchanged) return false;
		}

		const float progress = weight();
		const auto interpolate = [progress](uint8_t a, uint8_t b) {
			return uint8_t(std::lround(std::lerp(float(a), float(b), progress)));
		};
		source_hidden = target_hidden = false;
		provinces.resize(snapshot.size());
		for(size_t i = 1; i < snapshot.size(); ++i) {
			auto& value = provinces[i];
			const auto [terra, fog] = target(snapshot[i]);
			value.from_terra = same_view ? interpolate(value.from_terra, value.to_terra) : terra;
			value.from_fog = same_view ? interpolate(value.from_fog, value.to_fog) : fog;
			value.to_terra = terra;
			value.to_fog = fog;
			source_hidden |= value.from_terra || value.from_fog;
			target_hidden |= terra || fog;
		}
		observer = next_observer;
		elapsed = {};
		duration = same_view ? std::max(fade, preview_clock::duration::zero()) : preview_clock::duration::zero();
		return true;
	}

	bool active() const { return target_hidden || (elapsed < duration && source_hidden); }
	bool target_unexplored(uint16_t province) const {
		return province < provinces.size() && provinces[province].to_terra != 0;
	}
	bool concealed(uint16_t province) const {
		if(province >= provinces.size()) return false;
		auto const& item = provinces[province];
		return std::lerp(float(item.from_terra), float(item.to_terra), weight()) >= 254.5f;
	}
	// Fogged or unexplored in the target state: EU4 draws no units there (FUN_1410b6c50 skips provinces whose fog
	// flag, province +0x958 bit 2 set by FUN_140a0b150, is on).
	bool unseen(uint16_t province) const {
		if(province >= provinces.size()) return false;
		auto const& item = provinces[province];
		return item.to_fog != 0 || item.to_terra != 0;
	}
	std::span<const std::byte> pixels() const { return std::as_bytes(std::span(provinces)); }
};
}
