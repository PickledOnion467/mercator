#pragma once
#include "eu4_preview_cores.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"

// The AI's threat list (eu4.exe FUN_140189e70, ai_strategy.cpp:0xf11 "RebuildThreatList"; docs/EU4_AI_TRACE.md "The
// threat list"). For an AI country A it scores every other country B; scores above 1,000 are posted (rounded to whole
// units) as the save's `ai = { threat = { id value } }`. All arithmetic in the exe's integers (thousandths) and 17.15
// fixed point.
namespace extension {
namespace {
struct preview_threat_map {
	std::vector<int> provinces, ports;                     // +0x1344, +0x1c74 (cored coastal provinces)
	std::vector<std::unordered_map<unsigned, int>> borders; // +0x1c38[B]: province-to-province borders with B
	std::vector<int64_t> strength;                         // +0x96c0, 17.15
};

inline preview_threat_map preview_threat_inputs(preview_catalog const& catalog) {
	preview_threat_map m;
	const size_t n = catalog.countries.size();
	m.provinces.assign(n, 0);
	m.ports.assign(n, 0);
	m.borders.assign(n, {});
	m.strength.assign(n, 0);
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const auto owner = catalog.owners[p];
		if(!owner || owner >= n || catalog.province_profiles[p].kind != preview_province_kind::land) continue;
		++m.provinces[owner];
		// +0x1c74 (FUN_14093fe30): coastal provinces (+0x468 sea link, +0x550 set) whose core list +0x490 holds the owner.
		if(catalog.province_profiles[p].coastal && preview_has_core(catalog, uint16_t(p), owner)) ++m.ports[owner];
		// FUN_14040e770: each neighbour owned by another country adds one border with it.
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p])
				if(q < catalog.owners.size() && catalog.owners[q] && catalog.owners[q] != owner) ++m.borders[owner][catalog.owners[q]];
	}
	for(unsigned id = 1; id < n; ++id) m.strength[id] = std::llround(preview_ai_land_strength(catalog, id) * 32768.0);
	return m;
}

// The border distance between two countries (FUN_1402d0b30, the +0x23b0 table): the minimum over pairs of their
// provinces of 0 for neighbours, else int(float(sqrt(dx^2 + dy^2)) x 1000 + 0.5) / 1000 (FUN_14088a1a0, x wrapping at the
// map width). Positions: Mercator's unit positions (map/positions.txt); which positions the exe's table +0x7c holds is
// not identified. Each side's provinces include its subjects' when the subject type counts_for_borders (+0x151); the
// tribe's land (+0x9a78 +0x28) is not included.
// common/subject_types counts_for_borders: default yes; no for tributary_state, trade_protectorate and
// cultural_sphere_of_influence_subject (nahuatl_tributary copies tributary_state but sets yes).
inline bool preview_subject_counts_for_borders(std::string const& type) {
	return type != "tributary_state" && type != "trade_protectorate" && type != "cultural_sphere_of_influence_subject";
}
// FUN_1402d0b30's province set for one country: its own provinces (+0x2338) and those of each subject (+0x1a18) whose
// subject type counts for borders (+0x151).
inline std::vector<uint16_t> preview_border_provinces(preview_catalog const& catalog, std::vector<std::vector<uint16_t>> const& owned, unsigned x) {
	std::vector<uint16_t> out = owned[x];
	for(unsigned s = 1; s < catalog.countries.size() && s < owned.size(); ++s)
		if(catalog.countries[s].overlord == x && preview_subject_counts_for_borders(catalog.countries[s].subject_type))
			out.insert(out.end(), owned[s].begin(), owned[s].end());
	return out;
}
inline int preview_border_distance(preview_catalog const& catalog, std::vector<uint16_t> const& a, std::vector<uint16_t> const& b, glm::vec2 map_size) {
	int best = 0xffff;
	for(const auto p : a) {
		for(const auto q : b) {
			if(p < catalog.neighbors.size() && std::ranges::find(catalog.neighbors[p], q) != catalog.neighbors[p].end()) return 0;
			if(p >= catalog.army_positions.size() || q >= catalog.army_positions.size()) continue;
			const auto pa = glm::round(catalog.army_positions[p] * map_size), pb = glm::round(catalog.army_positions[q] * map_size);
			int dx = std::abs(int(pa.x) - int(pb.x));
			if(dx > int(map_size.x) / 2) dx = int(map_size.x) - dx;
			const int dy = int(pa.y) - int(pb.y);
			const int d = int(float(std::sqrt(double(dx * dx + dy * dy))) * 1000.0f + 0.5f) / 1000;
			best = std::min(best, d);
		}
	}
	return best;
}

inline bool preview_any_casus_belli(preview_catalog const& catalog, unsigned holder, unsigned target) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	for(auto const& [type, def] : catalog.cb_types)
		if(preview_has_casus_belli(catalog, holder, target, type, year).value_or(false)) return true;
	return false;
}

// One posted threat: B, the value, and its terms for checking (base + opinion term, the near term, the distance, the
// strength ratio in 17.15, the far scale in thousandths).
struct preview_threat_entry { std::array<int, 10> terms{}; unsigned b = 0; int value = 0; int base = 0, near_add = 0, distance = 0, cb = 0; int64_t ratio = 0, far_scale = 0; };
// Returns every B scored above 1,000.
inline std::vector<preview_threat_entry> preview_ai_threat_list(preview_catalog const& catalog, preview_threat_map const& m,
		std::vector<std::vector<uint16_t>> const& owned, unsigned a, glm::vec2 map_size) {
	std::vector<preview_threat_entry> out;
	if(a == 0 || a >= catalog.countries.size() || m.provinces[a] == 0) return out;
	const auto border_a = preview_border_provinces(catalog, owned, a);
	auto const& ca = catalog.countries[a];
	const int n_a = m.provinces[a];
	const int64_t own = std::max<int64_t>(0, m.strength[a]); // max(A's strength, the runtime minimum 1423582d0 = 0)
	for(unsigned b = 1; b < catalog.countries.size(); ++b) {
		if(b == a || m.provinces[b] == 0) continue;
		auto const& cb = catalog.countries[b];
		if(cb.tag == "REB" || cb.tag == "PIR" || cb.tag == "NAT") continue;
		// B being A's subject skips B: the test reads A's own relation record about B (A +0x1510, indexed by B) with
		// FUN_140a6ade0, which holds the link on the overlord's side, so a subject still lists its overlord (the
		// England1444 save: subjects list their overlord in 63 of 63 vassal pairs, overlords list a subject once). The
		// exception for subject types with +0x11a set, +0x118 / +0x11b clear and B's +0x1fc8 above A's is not modelled.
		if(cb.overlord == a) continue;
		// B keeps A as a historical friend (FUN_1403c4e90, +0x2148).
		if(std::ranges::find(cb.historical_friends, ca.tag) != cb.historical_friends.end()) continue;
		const int n_b = m.provinces[b];
		const int64_t r = (m.strength[b] + 0x8000) * 0x8000 / (own + 0x8000);
		const int ratio = (n_a * 1000 * 1000) / (n_b * 1000);
		if(ratio > 3000 && r < 0x4000) continue;
		// Base: the emperor +50,000 (noise FUN_14018f0b0 is 0 with gamestate +0x23a3 clear); +100,000 when the relation
		// carries bit 3 of +0x45 in B's relation record about A, read from the save key `has_core_claim`
		// (FUN_140a65920): B holds a core on a province A owns.
		int base = cb.is_emperor ? 50000 : 0;
		bool owns_cores = false;
		for(auto const& p : owned[a]) if(preview_has_core(catalog, p, b)) { owns_cores = true; break; }
		if(owns_cores) base += 100000;
		// A's aggressive expansion towards B (FUN_140383db0, whole points) x -1000 (x -5000 for the emperor), doubled and
		// + n_B x 1000 when B is a human player: the gamestate table +0x1d48 is non-zero for players (the threat test is
		// "table empty or B's entry non-zero"; the maintenance floor of 0.75 for entries of 0 is the AI's).
		double ae = 0;
		for(auto const& o : ca.opinions) if(o.target == b && o.modifier == "aggressive_expansion") ae += o.value;
		int term = int(int64_t(int(ae) * 1000) * -(cb.is_emperor ? 5000 : 1000) / 1000);
		const bool human = b == catalog.player || b == catalog.rolled_player;
		if(human) term = term * 2 + n_b * 1000;
		int score = base + term;
		int near_add = 0, cb_add = 0;
		std::array<int, 10> terms{};
		terms[0] = n_b; terms[1] = cb.is_emperor; terms[2] = owns_cores; terms[3] = int(ae);
		if(cb.religion_key == ca.religion_key) score += 50000;
		if(!ca.religion_group_key.empty() && cb.religion_group_key == ca.religion_group_key) score += 25000;
		if(cb.culture_group_key != ca.culture_group_key && !preview_culture_accepted(catalog, ca, cb.culture_key)) score += 40000;
		const int before = score;
		terms[4] = cb.religion_key == ca.religion_key; terms[5] = cb.religion_group_key == ca.religion_group_key;
		terms[6] = cb.culture_group_key != ca.culture_group_key && !preview_culture_accepted(catalog, ca, cb.culture_key);
		// Near: within DIPLOMATIC_INTEREST_DISTANCE (150) / 2 when both are coastal, else bordering only.
		const int64_t reach = (m.ports[a] < 1 || m.ports[b] < 1) ? 0 : 150 * 1000 / 2;
		const int64_t distance = int64_t(preview_border_distance(catalog, border_a, preview_border_provinces(catalog, owned, b), map_size)) * 1000;
		bool is_near = false;
		int64_t far_scale = 1000;
		if(distance <= reach) {
			is_near = true;
			const auto found = m.borders[a].find(b);
			int64_t add = int64_t(found == m.borders[a].end() ? 0 : found->second) * 1000 * 25 + 100000;
			if(ca.capital && preview_has_core(catalog, ca.capital, b)) add = add * 1500 / 1000;
			bool by_capital = false;
			if(ca.capital < catalog.neighbors.size())
				for(const auto q : catalog.neighbors[ca.capital]) if(q < catalog.owners.size() && catalog.owners[q] == b) { by_capital = true; break; }
			if(by_capital) add = add * 1500 / 1000;
			near_add = int(add);
			terms[7] = found == m.borders[a].end() ? 0 : found->second; terms[8] = (ca.capital && preview_has_core(catalog, ca.capital, b)) + 2 * by_capital;
			score += int(add);
		} else {
			const int64_t cap = int64_t(std::min(7 * n_a, 300)) * 1000;
			far_scale = 0;
			if(distance <= cap && n_a < n_b && own + 0x8000 < m.strength[b] + 0x8000)
				far_scale = cap == 0 ? -1 : (cap - distance) * 1000 / cap;
			if(far_scale == 0) continue;
		}
		// B holds a casus belli on A and A none on B: + 50,000 x min(n_B, 4) (FUN_14036e510; the usability test against
		// MAX_ANNEX_SIZE / MAX_WARSCORE is not modelled).
		if(preview_any_casus_belli(catalog, b, a) && !preview_any_casus_belli(catalog, a, b)) cb_add = 50000 * std::min(n_b, 4);
		score += cb_add;
		terms[9] = cb_add != 0;
		const int64_t capped = std::min<int64_t>(r, 0x20000);
		const float fr = float(capped) * 3.0517578e-5f;
		float fx = fr * 1000.0f + 0.5f;
		if(fr < 0.0f) fx = std::floor(fx);
		int64_t value = int64_t(int(fx)) * score / 1000;
		if(!is_near) value = far_scale * value / 1000;
		if(value > 1000) out.push_back({terms, b, int((value >= 0 ? value + 500 : value - 500) / 1000), before, near_add, int(distance / 1000), cb_add, r, far_scale});
	}
	// FUN_140184360 hands the list to FUN_14017fc00, which rescales it when the top entry exceeds 400: the top becomes
	// 400 and every other value v becomes round(v x 1e6 / k) / 1000 (truncated), with k = top x 1e6 / 400000.
	if(!out.empty()) {
		const auto top = std::ranges::max_element(out, {}, &preview_threat_entry::value);
		const int64_t top_value = top->value;
		if(top_value > 400) {
			const int64_t k = top_value * 1000000 / 400000;
			for(auto& e : out) {
				if(&e == &*top) { e.value = 400; continue; }
				int64_t x = int64_t(e.value) * 1000000 / k;
				x = x < 0 ? x - 500 : x + 500;
				e.value = int(x / 1000);
			}
		}
	}
	return out;
}
} // namespace
} // namespace extension
