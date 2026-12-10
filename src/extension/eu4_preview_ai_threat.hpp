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
// The antagonism RebuildEnemyList adds (eu4.exe FUN_14018b370, ai_strategy.cpp:4368, through FUN_14017e970 into the AI
// strategy's antagonize list +0xf0 / map +0x108, which the save writes as ai antagonize, FUN_14017ca00 token 0x2cf0).
// For actor a and each other country x:
// - s = the summed values (x 1000) of a's wanted provinces (strategy +0x98, the save's conquer_prov) owned by x or by a
//   subject of x; flags when one value is at least 200 / 400;
// - n = x's provinces (+0x1344) plus its subjects' (+0x1a18); D = min(5000, n x 1000 x 1000 / 5000 + 1000);
// - v = min(400000, 5 s x 1000 / D), + 100000 with a value of 200 or more, + 200000 instead with one of 400 or more;
// - when v > 0: + 25000 when the religion test FUN_14036e300 fails (taken as: x's religion differs), + 50000 when the
//   religion groups differ (+0xf30 -> +0xd8);
// - added as round(v / 1000) when v >= 1000.
// Checked with the save's own conquer_prov (England1444_11_13): 1,859 of 3,256 antagonize entries exact; the save is
// higher in 31 only, so the rest are the negative terms not ported. Not ported (inputs missing): the same-overlord zero,
// the same-continent claim +1000000, the league (+0x360) -200000, the curia opinion term,
// allies' -(trust - 50) x 2000, the coalition terms (+25000 / -100000 / -200000), the +0x2160 list -120000, the date
// factor toward human targets and the defender-of-the-faith terms. Mercator's wanted provinces are the mission term only.
inline std::vector<std::pair<unsigned, int>> preview_ai_enemy_antagonism(preview_catalog const& catalog, std::vector<int> const& provinces, unsigned a) {
	std::vector<std::pair<unsigned, int>> out;
	const size_t n = catalog.countries.size();
	if(!a || a >= n) return out;
	auto const& ca = catalog.countries[a];
	std::vector<int64_t> s(n, 0);
	std::vector<uint8_t> flag(n, 0);
	for(auto const& [p, value] : ca.ai_wanted) {
		if(p >= catalog.owners.size()) continue;
		const unsigned o = catalog.owners[p];
		if(!o || o >= n) continue;
		for(const unsigned x : {o, catalog.countries[o].overlord}) {
			if(!x || x >= n) continue;
			s[x] += int64_t(value) * 1000;
			if(value >= 200) flag[x] |= 1;
			if(value >= 400) flag[x] |= 2;
		}
	}
	std::vector<int> count(provinces.begin(), provinces.end());
	count.resize(n, 0);
	for(unsigned x = 1; x < n; ++x)
		if(const unsigned o = catalog.countries[x].overlord; o && o < n && catalog.countries[x].owned) count[o] += x < provinces.size() ? provinces[x] : 0;
	for(unsigned x = 1; x < n; ++x) {
		if(x == a || !catalog.countries[x].owned || s[x] == 0) continue;
		const int64_t d = std::min<int64_t>(5000, int64_t(count[x]) * 1000 * 1000 / 5000 + 1000);
		int64_t v = std::min<int64_t>(400000, s[x] * 5 * 1000 / d);
		if(flag[x] & 1) v += (flag[x] & 2) ? 200000 : 100000;
		if(v > 0) {
			auto const& cx = catalog.countries[x];
			// + 200000 for a historical rival (country +0x2178, the save's historical_rivals; game rule +0x2150 +0x34 not
			// 2 or 3) that is not a's subject; - 120000 for a historical friend (+0x2148) unless relation bit 0x45 & 8
			// (not identified; taken as clear).
			if(std::ranges::find(ca.historical_rivals, cx.tag) != ca.historical_rivals.end() && cx.overlord != a) v += 200000;
			if(std::ranges::find(ca.historical_friends, cx.tag) != ca.historical_friends.end()) v -= 120000;
			if(cx.religion_key != ca.religion_key) v += 25000;
			if(catalog.religion_group_of(cx.religion_key) != catalog.religion_group_of(ca.religion_key)) v += 50000;
		}
		if(v >= 1000) out.push_back({x, int((v + 500) / 1000)});
	}
	// The strategy's merge FUN_14017fc00 on the sorted list: when the first (largest) entry is above 400, it becomes 400
	// and every other v becomes round(v x 1000 / f), f = top x 1000 x 1000 / 400000. This is the save's 400 ceiling and the
	// k / (k + 1) ratios (England1444_11_13 with its own conquer_prov: 2,179 of 3,256 exact, from 1,859).
	std::ranges::stable_sort(out, [](auto const& l, auto const& r) { return l.second > r.second; });
	if(!out.empty() && out.front().second > 400) {
		const int64_t f = int64_t(out.front().second) * 1000 * 1000 / 400000;
		out.front().second = 400;
		for(size_t i = 1; i < out.size(); ++i) {
			int64_t w = int64_t(out[i].second) * 1000 * 1000 / f;
			w += w < 0 ? -500 : 500;
			out[i].second = int(w / 1000);
		}
	}
	return out;
}
// The AI's military feasibility of a war of a on t (eu4.exe FUN_140131340, ai_foreignminister.cpp; docs/EU4_AI_TRACE.md
// "The military feasibility"). Each country of the coalition (preview_war_sides: what the declaration would call in)
// counts with a weight w (FUN_140130d30, read from the disassembly), the enemy side's negated, a country in both kept
// at its larger |w| (FUN_140131220):
// - w = 1 for a and t; otherwise b = 1.3 - liberty desire x 0.01 for a subject of a or t (liberty desire clamped to
//   MIN/MAX_LIBERTY_DESIRE 0 - 100; b at least 0.2, at most 1), else 0.7 on a's side and 0.9 on t's;
// - x = (the larger border distance to a and to t) / OVERSEAS_DISTANCE (150) + 1, integer; b / x for t's side,
//   (b / x + b) / 2 for a's;
// - x 0.9 when already at war (+0x1988); on a's side x 0.9 for a human country (the gamestate table +0x1d48).
// Sums: land strength (FUN_14093c790, +0x96c0) and naval strength (FUN_14036e7a0, +0x9968) times w.
// L = a's own land / (a's own land + t's side land) (the +0x12d8 slot, i.e. +0x96c0 of a); N = a's side land / both
// sides' land. r = (4 N + L) / 5 (DAT_141dc17d8 4, DAT_141dc17f4 5); L below 0.2 (DAT_141dc1540) fails.
// Possible when r reaches 0.6, or 0.45 when weak (manpower below half its maximum, unless N >= 0.75 (DAT_141dc15b4)
// and L >= 0.5); then ai_militarist -0.03, ai_capitalist +0.05, ai_diplomat +0.1. Easy: r >= 0.8 and L >= 0.7.
// Not ported (no inputs; noted in docs/UNATTENDED_REPORT_2026-12-09.md): the busy-army factor max(0.2, 1 - n /
// FUN_14033eb70), the +0xd10 unrest factor, the +0x289b flags, the +0x494 scaling, the sides flag F (the emperor and
// independence cases, 9 N + L over 10, the random -0.04 / -0.6), the plan re-check -0.02 and the weak flag's
// war-exhaustion and FUN_1407ac7f0 branches.
struct preview_war_feasibility { double L = 0, N = 0, r = 0; int naval_share = 0; bool possible = false, easy = false; };
inline preview_war_feasibility preview_ai_war_feasibility(preview_catalog const& catalog, std::vector<std::vector<uint16_t>> const& owned,
		unsigned a, unsigned t, glm::vec2 map_size) {
	preview_war_feasibility f;
	if(!a || !t || a >= catalog.countries.size() || t >= catalog.countries.size()) return f;
	const auto [ours, theirs] = preview_war_sides(catalog, a, t);
	const auto border_a = preview_border_provinces(catalog, owned, a), border_t = preview_border_provinces(catalog, owned, t);
	const auto at_war = [&](unsigned x) {
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, x) != w.attackers.end() || std::ranges::find(w.defenders, x) != w.defenders.end(); });
	};
	const auto weight = [&](unsigned x, bool enemy) {
		if(x == a || x == t) return 1.0;
		auto const& k = catalog.countries[x];
		double b;
		if(k.overlord && (k.overlord == a || k.overlord == t)) {
			b = 1.3 - std::clamp(std::max(0.0, k.liberty_desire), 0.0, 100.0) * 0.01;
			b = b < 0.2 ? 0.2 : std::min(1.0, b);
		} else b = enemy ? 0.9 : 0.7;
		const auto mine = preview_border_provinces(catalog, owned, x);
		const int d = std::max(preview_border_distance(catalog, mine, border_a, map_size), preview_border_distance(catalog, mine, border_t, map_size));
		const double steps = double(d / 150 + 1);
		b = enemy ? b / steps : (b / steps + b) * 0.5;
		if(at_war(x)) b *= 0.9;
		if(!enemy && (x == catalog.player || x == catalog.rolled_player)) b *= 0.9;
		return b;
	};
	std::unordered_map<unsigned, double> w;
	const auto add = [&](unsigned x, double v) {
		const auto found = w.find(x);
		if(found == w.end()) w[x] = v;
		else if(found->second >= 0 && std::abs(v) > std::abs(found->second)) found->second = v;
	};
	add(a, 1.0);
	add(t, -1.0);
	for(const auto x : theirs) add(x, -weight(x, true));
	for(const auto x : ours) add(x, weight(x, false));
	float our_land = 0.01f, their_land = 0.01f, our_navy = 0.01f, their_navy = 0.01f; // DAT_141dc14ec
	for(auto const& [x, v] : w) {
		const float land = float(preview_ai_land_strength(catalog, x)), navy = float(preview_navy_strength(catalog, x));
		if(v < 0) { their_land -= land * float(v); their_navy -= navy * float(v); }
		else { our_land += land * float(v); our_navy += navy * float(v); }
	}
	const float own = float(preview_ai_land_strength(catalog, a));
	f.L = own / (own + their_land);
	f.N = our_land / (their_land + our_land);
	f.naval_share = int(std::floor(our_navy * 1000.f + 0.5f)) + int(std::floor(their_navy * 1000.f + 0.5f)) == 0 ? 0
		: int(int64_t(std::floor(our_navy * 1000.f + 0.5f)) * 1000 / (int64_t(std::floor(our_navy * 1000.f + 0.5f)) + int64_t(std::floor(their_navy * 1000.f + 0.5f))));
	auto const& ca = catalog.countries[a];
	const bool weak = !(ca.military.manpower >= ca.economy.max_manpower / 2.0 || (f.N >= 0.75 && f.L >= 0.5));
	if(f.L < 0.2) return f;
	f.r = (f.N * 4.0 + f.L) / 5.0;
	double threshold = weak ? 0.45 : 0.6;
	if(ca.ai_personality == "ai_militarist") threshold -= 0.03;
	else if(ca.ai_personality == "ai_capitalist") threshold += 0.05;
	else if(ca.ai_personality == "ai_diplomat") threshold += 0.1;
	f.possible = f.r >= threshold;
	f.easy = f.possible && f.r >= 0.8 && f.L >= 0.7;
	return f;
}
} // namespace
} // namespace extension
