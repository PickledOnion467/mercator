#pragma once

namespace extension {
namespace {
// EU4's trade boats: the small ships (and carts over land) that sail back and forth along each trade route.
//
// As eu4.exe runs them:
//  - FUN_1413f6bf0 (after FUN_1413f6220 builds the route's point list) gives each route clamp(the source node's outgoing
//    link count, 1, 8) boats (node +0x98, 0x78 bytes a link). Each takes its flag from a weighted pick without
//    replacement (FUN_1417129b0): every upstream node (node +0x80) weighs 100 and gives the owner of its first owned
//    member; with nothing upstream, each own member weighs 100. A candidate with no owned province leaves the slot to
//    the next pick; when no candidate is left the boats without a flag are dropped.
//    A boat starts on segment rand % (points - 1) + 1, directions alternate from +1, the segment clamped to [1, points - 3]
//    going forward and [2, points - 2] going back, at t = rand % 1000 / 1000 (DAT_141dc1938). rand is the route's
//    MSVC-style generator (x * 0x343fd + 0x269ec3, two draws making 30 bits); its seed (route +0xd8) is not traced, so the
//    route's index seeds it.
//  - FUN_1413f7ee0 moves them each frame, the frame time clamped to 0.1 s (DAT_141dc1528). A boat runs a Catmull-Rom
//    curve (FUN_141094f10) through points idx - dir, idx, idx + dir, idx + 2 dir; t gains time x TRADE_GOODS_SPEED, scaled
//    down by (speed x 400 (DAT_141dc1910)) / step when the step would be longer than speed x 400. Its height is the
//    heightmap x 0.2, at least 19 (DAT_141dc1540, DAT_141dc1840). At t = 1 it moves to the next segment; past the last
//    (idx > points - 3) or the first (idx < 2) it turns: half a turn (pi) over 1 / TRADE_GOODS_ROTATE_SPEED seconds, in
//    place, then sails back. Its facing follows the direction of travel, blended 0.1 a frame (0x3dcccccd).
//  - The model's yaw is atan2(dz, dx) + pi of the step's direction (FUN_141a78da8 is atan2f; DAT_141dc17a8 = pi), kept
//    within a half turn of the last one (+-2 pi, DAT_141dc17fc / DAT_141dc1a50). Mercator's yaw runs the other way
//    round from +z, so the half turn is added where the yaw is made (model_yaw): without it the boats sailed stern first
//    (reported in the live game, 2026-12-16).
//  - The model is a boat over water and a cart over land (FUN_1413f7780, the province under it, type 0 naval, 1 land),
//    rebuilt with the flag's current owner when that changes. A boat is hidden where the player cannot see (the
//    province's fog flag) or when its flag's province is undiscovered.
class preview_trade_boats {
public:
	struct boat {
		int segment = 1, direction = 1;
		float t = 0.f;
		bool turning = false;
		float turn_from = 0.f, turn_to = 0.f, yaw = 0.f;
		glm::vec2 facing{0.f, 1.f};
		glm::vec3 position{};
		uint16_t flag_province = 0; // compact id
		unsigned flag_country = 0;
		int land = -1;              // 0 boat, 1 cart, -1 not yet placed
	};
	struct route {
		std::vector<glm::vec3> points;
		std::vector<boat> boats;
		uint32_t seed = 0;
	};
	std::vector<route> routes;
	float speed = .02f, rotate_speed = .2f; // TRADE_GOODS_SPEED, TRADE_GOODS_ROTATE_SPEED (FUN_14048c940 binds them)
	static constexpr float max_frame = .1f;       // DAT_141dc1528
	static constexpr float step_scale = 400.f;    // DAT_141dc1910
	static constexpr float facing_blend = .1f;    // 0x3dcccccd
	static constexpr unsigned max_boats = 8;

	// Mercator's model yaw for a facing (dx, dy in map rows): the travel direction plus EU4's half turn.
	static float model_yaw(glm::vec2 facing) { return std::atan2(facing.x, -facing.y) + 3.1415927f; }

	static int next(uint32_t& seed) {
		const uint32_t a = seed * 0x343fdu + 0x269ec3u;
		const uint32_t b = a * 0x343fdu + 0x269ec3u;
		seed = b;
		return int(((b >> 16) & 0x7fffu) * 0x8000u + ((a >> 16) & 0x7fffu));
	}

	template<class OwnerOf>
	void build(preview_catalog const& catalog, std::span<const uint8_t> heights, unsigned width, unsigned height,
			std::span<const uint16_t> compact_of, OwnerOf owner_of) {
		routes.clear();
		uint32_t index = 0;
		for(auto const& curve : catalog.trade_route_curves) {
			route r;
			r.seed = index++;
			r.points = preview_trade_routes::route_points(curve, catalog.trade_positions, heights, width, height);
			const int n = int(r.points.size());
			if(n < 5) { routes.push_back(std::move(r)); continue; }
			const unsigned count = std::clamp(curve.links, 1u, max_boats);
			std::vector<int> weights(curve.flag_sources.size(), 100);
			int direction = 1;
			for(unsigned slot = 0; slot < count;) {
				int total = 0;
				for(const auto w : weights) total += w;
				if(!total) break;
				int pick = next(r.seed) % total, chosen = 0;
				while(pick >= weights[chosen]) pick -= weights[chosen++];
				weights[chosen] = 0;
				boat b;
				for(const auto original : curve.flag_sources[chosen]) {
					const auto id = original < compact_of.size() ? compact_of[original] : uint16_t(0);
					if(id && owner_of(id)) { b.flag_province = id; b.flag_country = owner_of(id); break; }
				}
				if(!b.flag_country) continue; // the slot goes to the next pick
				b.segment = next(r.seed) % (n - 1) + 1;
				b.direction = direction;
				if(direction < 1) {
					if(b.segment <= 1) b.segment = 2;
					else if(b.segment > n - 2) b.segment = n - 2;
				} else {
					if(b.segment < 1) b.segment = 1;
					else if(b.segment > n - 3) b.segment = n - 3;
				}
				direction = -direction;
				b.t = float(next(r.seed) % 1000) / 1000.f;
				b.position = sample(r, b, b.t);
				const auto ahead = sample(r, b, std::min(1.f, b.t * 1.5f)); // FUN_1413f6bf0: the point at t x 1.5
				const glm::vec2 d{ahead.x - b.position.x, ahead.z - b.position.z};
				if(glm::dot(d, d) > 1e-12f) b.facing = glm::normalize(d);
				b.yaw = model_yaw(b.facing);
				r.boats.push_back(b);
				++slot;
			}
			routes.push_back(std::move(r));
		}
	}

	static glm::vec3 sample(route const& r, boat const& b, float t) {
		const int n = int(r.points.size());
		const auto at = [&](int i) { return r.points[size_t(std::clamp(i, 0, n - 1))]; };
		return preview_trade_routes::catmull_rom(at(b.segment - b.direction), at(b.segment), at(b.segment + b.direction),
			at(b.segment + 2 * b.direction), t);
	}

	void step(float seconds, std::span<const uint8_t> heights, unsigned width, unsigned height) {
		const float dt = std::clamp(seconds, 0.f, max_frame);
		if(dt <= 0.f) return;
		for(auto& r : routes) {
			const int n = int(r.points.size());
			for(auto& b : r.boats) {
				if(b.turning) {
					b.t = std::min(1.f, b.t + dt * rotate_speed);
					b.yaw = (1.f - b.t) * b.turn_from + b.t * b.turn_to;
					if(b.t >= 1.f) {
						b.turning = false;
						b.yaw = std::fmod(b.yaw, 6.2831853f);
						b.facing = {std::sin(b.yaw - 3.1415927f), -std::cos(b.yaw - 3.1415927f)};
						b.t = 0.f;
					}
					continue;
				}
				const auto old = b.position;
				float t = std::min(1.f, b.t + dt * speed);
				auto p = sample(r, b, t);
				const float limit = speed * step_scale;
				const auto delta = p - old;
				if(const float length2 = glm::dot(delta, delta); limit * limit < length2) {
					t = std::clamp(b.t + dt * speed * std::sqrt(limit * limit / length2), 0.f, 1.f);
					p = sample(r, b, t);
				}
				b.t = t;
				p.y = preview_trade_routes::lift_height({p.x, p.z}, heights, width, height);
				b.position = p;
				const glm::vec2 d{p.x - old.x, p.z - old.z};
				if(glm::dot(d, d) > 1e-12f) {
					b.facing = glm::normalize(glm::mix(b.facing, glm::normalize(d), facing_blend));
					b.yaw = model_yaw(b.facing);
				}
				if(b.t < 1.f) continue;
				b.t = 0.f;
				b.segment += b.direction;
				const bool turn = (b.direction > 0 && b.segment > n - 3) || (b.direction < 0 && b.segment < 2);
				if(!turn) continue;
				b.segment = b.direction > 0 ? n - 2 : 1;
				b.direction = -b.direction;
				b.turning = true;
				b.turn_from = b.yaw;
				b.turn_to = b.yaw + 3.1415927f;
			}
		}
	}
};
}
}
