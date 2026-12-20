#pragma once
#include <string_view>
#include "eu4_preview_cores.hpp"
#include <climits>
#include "eu4_preview_events.hpp"
#include "eu4_preview_military_sim.hpp"

// The AI's threat list (eu4.exe FUN_140189e70, ai_strategy.cpp:0xf11 "RebuildThreatList"; docs/EU4_AI_TRACE.md "The
// threat list"). For an AI country A it scores every other country B; scores above 1,000 are posted (rounded to whole
// units) as the save's `ai = { threat = { id value } }`. All arithmetic in the exe's integers (thousandths) and 17.15
// fixed point.
namespace extension {
using namespace std::string_view_literals;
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
	std::vector<std::vector<uint32_t>> armies(n); // one pass over the armies instead of one for every country
	for(size_t i = 0; i < catalog.armies.size(); ++i)
		if(!catalog.armies[i].navy && catalog.armies[i].owner < n) armies[catalog.armies[i].owner].push_back(uint32_t(i));
	for(unsigned id = 1; id < n; ++id) if(!armies[id].empty()) m.strength[id] = std::llround(preview_ai_land_strength(catalog, id, &armies[id]) * 32768.0);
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
	return type != "tributary_state"sv && type != "trade_protectorate"sv && type != "cultural_sphere_of_influence_subject"sv;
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
// The shortest distance between two province sets: 0 when a province of a neighbours one of b, else the smallest
// distance between army positions in map texels (x wrapping), int(float(sqrt) x 1000 + 0.5) / 1000. The minimum is
// taken over squared distances (the rounding is monotonic), adjacency by binary search, positions cached per thread.
// Army positions in whole map texels (glm::round(position x map size)), cached per thread.
struct preview_texel_cache { preview_catalog const* catalog = nullptr; glm::vec2 size{}; size_t count = 0; std::vector<glm::ivec2> at; };
inline preview_texel_cache const& preview_province_texels(preview_catalog const& catalog, glm::vec2 map_size) {
	thread_local preview_texel_cache cache;
	if(cache.catalog != &catalog || cache.size != map_size || cache.count != catalog.army_positions.size()) {
		cache.catalog = &catalog; cache.size = map_size; cache.count = catalog.army_positions.size();
		cache.at.resize(cache.count);
		for(size_t p = 0; p < cache.count; ++p) { const auto r = glm::round(catalog.army_positions[p] * map_size); cache.at[p] = glm::ivec2(int(r.x), int(r.y)); }
	}
	return cache;
}
// A lower bound of preview_border_distance's Euclidean part from the two sets' bounding boxes (x wrapping: a raw x
// difference within the gap..span range gives at least min(gap, width - span)).
struct preview_texel_box { int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN; };
inline preview_texel_box preview_box_of(preview_texel_cache const& t, std::vector<uint16_t> const& v) {
	preview_texel_box b;
	for(const auto p : v) if(p < t.count) { const auto q = t.at[p]; b.x0 = std::min(b.x0, q.x); b.x1 = std::max(b.x1, q.x); b.y0 = std::min(b.y0, q.y); b.y1 = std::max(b.y1, q.y); }
	return b;
}
inline double preview_box_gap(preview_texel_box const& a, preview_texel_box const& b, int width) {
	if(a.x0 > a.x1 || b.x0 > b.x1) return 0.0;
	const int gap_x = std::max({0, b.x0 - a.x1, a.x0 - b.x1});
	const int span_x = std::max(a.x1, b.x1) - std::min(a.x0, b.x0);
	const int dx = std::max(0, std::min(gap_x, width - span_x));
	const int dy = std::max({0, b.y0 - a.y1, a.y0 - b.y1});
	return std::sqrt(double(dx) * dx + double(dy) * dy);
}
// Whether a province of a neighbours one of b (b searched sorted; a copy is sorted when it is not).
inline bool preview_borders_touch(preview_catalog const& catalog, std::vector<uint16_t> const& a, std::vector<uint16_t> const& b) {
	thread_local std::vector<uint16_t> copy;
	std::vector<uint16_t> const* sorted = &b;
	if(!std::ranges::is_sorted(b)) { copy.assign(b.begin(), b.end()); std::ranges::sort(copy); sorted = &copy; }
	for(const auto p : a)
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p])
				if(std::ranges::binary_search(*sorted, uint16_t(q))) return true;
	return false;
}
// touch_only: return 0 (adjacent, or two army positions on one texel) or 0xffff, for callers to whom any positive
// distance is the same.
inline int preview_border_distance(preview_catalog const& catalog, std::vector<uint16_t> const& a, std::vector<uint16_t> const& b, glm::vec2 map_size,
		bool touch_only = false) {
	auto const& cache = preview_province_texels(catalog, map_size);
	if(a.empty() || b.empty()) return 0xffff;
	if(preview_borders_touch(catalog, a, b)) return 0;
	const int width = int(map_size.x);
	int64_t best2 = -1;
	for(const auto p : a) {
		if(p >= cache.count) continue;
		const auto pa = cache.at[p];
		for(const auto q : b) {
			if(q >= cache.count) continue;
			const auto pb = cache.at[q];
			int dx = std::abs(pa.x - pb.x);
			if(dx > width / 2) dx = width - dx;
			const int dy = pa.y - pb.y;
			const int64_t d2 = int64_t(dx * dx + dy * dy);
			if(best2 < 0 || d2 < best2) best2 = d2;
			if(touch_only && best2 == 0) return 0;
		}
	}
	if(best2 < 0 || touch_only) return best2 == 0 ? 0 : 0xffff;
	return std::min(0xffff, int(float(std::sqrt(double(best2))) * 1000.0f + 0.5f) / 1000);
}

// Each casus belli type's prerequisites_self for one holder, kept while the game does not change (one country's
// fabrication scoring checks many targets): -2 not yet evaluated, 0 false, 1 true, -1 undecided. A block that mentions
// FROM or calls a scripted trigger (which may read FROM) depends on the target and is not kept.
struct preview_cb_self_cache { std::vector<int8_t> result, cacheable; };
inline bool preview_block_target_free(preview_catalog const& catalog, mercator::eu4::script::Document const& doc, uint32_t block) {
	const auto from = [](std::string_view w) { return w == "FROM"sv || w == "from"sv || w == "From"sv; };
	std::vector<uint32_t> stack{block};
	while(!stack.empty()) {
		auto const& n = doc.nodes[stack.back()];
		stack.pop_back();
		if(from(n.key) || from(n.value) || catalog.scripted_triggers.contains(n.key)) return false;
		for(auto c = n.first_child; c; c = doc.nodes[c].next_sibling) stack.push_back(c);
	}
	return true;
}
// The whole cache for one holder, so that several threads can then read it: preview_any_casus_belli writes to a filled
// cache no more. cacheable (preview_cb_self_cacheable) is the same for every holder.
inline void preview_fill_cb_self_cache(preview_catalog const& catalog, unsigned holder, preview_cb_self_cache& cache, std::vector<int8_t> const& cacheable) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	cache.cacheable = cacheable;
	cache.result.assign(cacheable.size(), -2);
	size_t k = 0;
	for(auto const& [type, def] : catalog.cb_types) {
		const size_t at = k++;
		if(cacheable[at] != 1) continue;
		const auto held = preview_eval_trigger(*catalog.event_documents[def.document], def.prerequisites_self, {&catalog, holder, year, 0, holder});
		cache.result[at] = held == false ? int8_t(0) : held ? int8_t(1) : int8_t(-1);
	}
}
// For each casus belli type, whether its prerequisites_self can be kept for a holder (0 also where there is none to keep).
inline std::vector<int8_t> preview_cb_self_cacheable(preview_catalog const& catalog) {
	std::vector<int8_t> out;
	for(auto const& [type, def] : catalog.cb_types)
		out.push_back(!def.triggered_only && def.document < catalog.event_documents.size() && def.prerequisites_self &&
			preview_block_target_free(catalog, *catalog.event_documents[def.document], def.prerequisites_self) ? 1 : 0);
	return out;
}
// Whether holder has any casus belli on target: preview_has_casus_belli over every type, true when one holds.
inline bool preview_any_casus_belli(preview_catalog const& catalog, unsigned holder, unsigned target, preview_cb_self_cache* cache = nullptr) {
	const int year = int((catalog.start_days + catalog.today) / 365);
	if(!cache) {
		for(auto const& [type, def] : catalog.cb_types)
			if(preview_has_casus_belli(catalog, holder, target, type, year).value_or(false)) return true;
		return false;
	}
	if(holder >= catalog.countries.size()) return false;
	auto const& c = catalog.countries[holder];
	if(cache->result.size() != catalog.cb_types.size()) { cache->result.assign(catalog.cb_types.size(), -2); cache->cacheable.assign(catalog.cb_types.size(), -1); }
	size_t i = 0;
	for(auto const& [type, def] : catalog.cb_types) {
		const size_t k = i++;
		// The same steps as preview_has_casus_belli, with prerequisites_self kept per type.
		if(std::ranges::any_of(c.casus_belli, [&](auto const& cb) { return cb.target == target && cb.type == type && cb.until > int(catalog.today); })) return true;
		if(def.triggered_only || def.document >= catalog.event_documents.size()) continue;
		auto const& doc = *catalog.event_documents[def.document];
		const preview_trigger_scope scope{&catalog, holder, year, 0, holder, target};
		int8_t self = 1;
		if(def.prerequisites_self) {
			if(cache->cacheable[k] < 0) cache->cacheable[k] = preview_block_target_free(catalog, doc, def.prerequisites_self) ? 1 : 0;
			if(cache->cacheable[k] && cache->result[k] != -2) self = cache->result[k];
			else {
				const auto held = preview_eval_trigger(doc, def.prerequisites_self, scope);
				self = held == false ? int8_t(0) : held ? int8_t(1) : int8_t(-1);
				if(cache->cacheable[k]) cache->result[k] = self;
			}
			if(self == 0) continue;
		}
		if(def.prerequisites) {
			const auto held = preview_eval_trigger(doc, def.prerequisites, scope);
			if(held != true) continue;
		}
		if(self == 1) return true;
	}
	return false;
}

// One posted threat: B, the value, and its terms for checking (base + opinion term, the near term, the distance, the
// strength ratio in 17.15, the far scale in thousandths).
struct preview_threat_entry { std::array<int, 10> terms{}; unsigned b = 0; int value = 0; int base = 0, near_add = 0, distance = 0, cb = 0; int64_t ratio = 0, far_scale = 0; };
// Returns every B scored above 1,000.
inline std::vector<preview_threat_entry> preview_ai_threat_list(preview_catalog const& catalog, preview_threat_map const& m,
		std::vector<std::vector<uint16_t>> const& owned, unsigned a, glm::vec2 map_size,
		std::vector<std::vector<uint16_t>> const* all_borders = nullptr, // all_borders: preview_border_provinces of each country, precomputed
		std::vector<preview_cb_self_cache>* cb_self = nullptr) { // cb_self: preview_fill_cb_self_cache of each country, or none
	std::vector<preview_threat_entry> out;
	if(a == 0 || a >= catalog.countries.size() || m.provinces[a] == 0) return out;
	const auto border_a = all_borders ? (*all_borders)[a] : preview_border_provinces(catalog, owned, a);
	// The countries whose border lists (preview_border_provinces) hold a neighbour of A's: a land province's owner, and
	// its overlord when the subject counts for borders. Distance 0 exactly for these.
	auto const& texels = preview_province_texels(catalog, map_size);
	const auto box_a = preview_box_of(texels, border_a);
	std::vector<char> touches(catalog.countries.size(), 0);
	for(const auto p : border_a)
		if(p < catalog.neighbors.size())
			for(const auto q : catalog.neighbors[p]) {
				if(q >= catalog.owners.size() || q >= catalog.province_profiles.size() || catalog.province_profiles[q].kind != preview_province_kind::land) continue;
				const unsigned o = catalog.owners[q];
				if(!o || o >= catalog.countries.size() || o >= owned.size()) continue;
				touches[o] = 1;
				const unsigned lord = catalog.countries[o].overlord;
				if(lord && lord < touches.size() && preview_subject_counts_for_borders(catalog.countries[o].subject_type)) touches[lord] = 1;
			}
	auto const& ca = catalog.countries[a];
	const int n_a = m.provinces[a];
	const int64_t own = std::max<int64_t>(0, m.strength[a]); // max(A's strength, the runtime minimum 1423582d0 = 0)
	for(unsigned b = 1; b < catalog.countries.size(); ++b) {
		if(b == a || m.provinces[b] == 0) continue;
		auto const& cb = catalog.countries[b];
		if(cb.tag == "REB"sv || cb.tag == "PIR"sv || cb.tag == "NAT"sv) continue;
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
		// The distance filter first (a pair it drops scores nothing, so the order does not change the list).
		const int64_t reach = (m.ports[a] < 1 || m.ports[b] < 1) ? 0 : int64_t(std::llround(catalog.defines.get("NAI.DIPLOMATIC_INTEREST_DISTANCE", 150.0) * 1000.0)) / 2; // the define 14233dbc8 / 2
		const int64_t far_cap = int64_t(std::min(7 * n_a, 300)) * 1000;
		const bool far_case = n_a < n_b && own + 0x8000 < m.strength[b] + 0x8000;
		int64_t distance = int64_t(0xffff) * 1000;
		if(touches[b]) distance = 0;
		else {
			// Not adjacent: the distance counts when at most the limit (0 with no reach and no far case: two army
			// positions on the same texel), and the box bound skips the pairs further apart.
			auto const& border_b = all_borders ? (*all_borders)[b] : preview_border_provinces(catalog, owned, b);
			const int64_t limit = std::max(reach, far_case ? far_cap : 0) / 1000;
			if(preview_box_gap(box_a, preview_box_of(texels, border_b), int(map_size.x)) <= double(limit + 1))
				distance = int64_t(preview_border_distance(catalog, border_a, border_b, map_size)) * 1000;
		}
		if(distance > reach && !(far_case && distance < far_cap)) continue;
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
		for(auto const& o : ca.opinions) if(o.target == b && o.modifier == "aggressive_expansion"sv) ae += o.value;
		int term = int(int64_t(int(ae) * 1000) * -(cb.is_emperor ? 5000 : 1000) / 1000);
		const bool human = preview_human(catalog, b, catalog.player) || b == catalog.rolled_player;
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
		if(preview_any_casus_belli(catalog, b, a, cb_self ? &(*cb_self)[b] : nullptr) &&
				!preview_any_casus_belli(catalog, a, b, cb_self ? &(*cb_self)[a] : nullptr)) cb_add = 50000 * std::min(n_b, 4);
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
// The AI's befriend list (eu4.exe FUN_14018c8f0, ai_strategy.cpp; docs/EU4_AI_TRACE.md "The befriend and antagonize
// scores"), posted through FUN_14017ecb0 and trimmed to 2 x diplomatic_upkeep (modifier 0x9f) entries. For A and each
// other country B with provinces, in thousandths:
//  - A's opinion of B x 0.5 (the noise FUN_14018f0b0 is 0 with gamestate +0x23a3 clear);
//  - for each T in A's threat list (+200), T not B, when B is near T (border distance at most DIPLOMATIC_INTEREST_DISTANCE
//    / 2 with both coastal, else bordering), T's threat value for B at least half A's for T (FUN_14017d670, the +0xe0
//    map) and T not B's subject: A's threat value x min((B strength + 1) / (T strength + 1), 4.0 (141fd3658)), the
//    ratio rounded to thousandths;
//  - A's threat value for B / 4 (/ 2 for ai_diplomat, FUN_140099e00) x 1000;
//  - + 1,000,000 for two subjects of the same overlord; + 400,000 for B in A's historical friends (+0x2148,
//    FUN_1403c4e90); B in A's historical rivals (+0x2178, FUN_1403c4e40) is skipped; the - 120,000 for A's +0x2160
//    list (FUN_1403c4ee0, not in Mercator's history) is left out;
//  - B's religion not accepted by A (FUN_14036e300: the same religion or a secondary-religion match): - 25,000 in the
//    same group, else - 50,000;
//  - above 25,000: + 50,000 same culture (+ 25,000 same culture group), + 50,000 same religion (+ 25,000 same group
//    or accepted), + 50,000 with FUN_1403739f0 (a royal marriage, the relation's +0x80 list);
//  - posted as (value + 500) / 1000 when at least 1,000.
// Left out (unidentified or not in Mercator): the HRE terms (+ 1,000,000 for a small non-member of the emperor's culture
// group with FUN_1403b7140, + / - 100,000 with FUN_140180f70), the opinion-modifier term FUN_140383e50 (+ 100,000), the
// gates on government (FUN_1407ac920, FUN_14040d2b0), on A's +0x2178 list, on the subject test FUN_1402f1620 and the core
// flag that sends B to the antagonize list instead.
inline std::vector<std::pair<unsigned, int>> preview_ai_befriend_list(preview_catalog const& catalog, preview_threat_map const& m,
		std::vector<std::vector<uint16_t>> const& borders, std::vector<std::vector<preview_threat_entry>> const& threats, unsigned a,
		glm::vec2 map_size, std::vector<std::vector<uint16_t>> const* owned_all = nullptr) { // owned_all: see preview_opinion_range
	std::vector<std::pair<unsigned, int>> out;
	if(a == 0 || a >= catalog.countries.size() || m.provinces[a] == 0) return out;
	auto const& ca = catalog.countries[a];
	const auto threat_of = [&](unsigned x, unsigned y) {
		if(x >= threats.size()) return 0;
		for(auto const& e : threats[x]) if(e.b == y) return e.value;
		return 0;
	};
	for(unsigned b = 1; b < catalog.countries.size(); ++b) {
		if(b == a || m.provinces[b] == 0) continue;
		auto const& cb = catalog.countries[b];
		if(cb.tag == "REB"sv || cb.tag == "PIR"sv || cb.tag == "NAT"sv || cb.overlord == a) continue;
		// B in A's historical rivals (+0x2178, FUN_1403c4e40) is skipped.
		if(std::ranges::find(ca.historical_rivals, cb.tag) != ca.historical_rivals.end()) continue;
		double opinion = 0;
		if(const auto r = preview_opinion_range(catalog, a, b, owned_all)) opinion = (r->first + r->second) / 2.0;
		int64_t value = int64_t(int(opinion)) * 1000 * 500 / 1000;
		for(auto const& e : threats[a]) {
			const unsigned t = e.b;
			if(t == b || t >= catalog.countries.size() || m.provinces[t] == 0) continue;
			const int mine = e.value, theirs = threat_of(t, b); // FUN_14017d670 on T's strategy for B
			if(mine / 2 > theirs || catalog.countries[t].overlord == b) continue;
			const int64_t reach = (m.ports[t] < 1 || m.ports[b] < 1) ? 0 : int64_t(std::llround(catalog.defines.get("NAI.DIPLOMATIC_INTEREST_DISTANCE", 150.0) * 1000.0)) / 2; // the define 14233dbc8 / 2
			if(int64_t(preview_border_distance(catalog, borders[b], borders[t], map_size, reach == 0)) * 1000 > reach) continue;
			const int64_t ratio = std::min<int64_t>((m.strength[b] + 0x8000) * 0x8000 / (m.strength[t] + 0x8000), 131072);
			const int64_t milli = std::llround(double(ratio) / 32768.0 * 1000.0);
			value += int64_t(mine) * 1000 * milli / 1000;
		}
		const int own = threat_of(a, b);
		value += int64_t(ca.ai_personality == "ai_diplomat"sv ? own / 2 : own / 4) * 1000;
		if(ca.overlord && ca.overlord == cb.overlord) value += 1000000;
		const auto listed = [&](std::vector<std::string> const& l) { return std::ranges::find(l, cb.tag) != l.end(); };
		if(listed(ca.historical_friends)) value += 400000;
		const bool same_group = !ca.religion_group_key.empty() && ca.religion_group_key == cb.religion_group_key;
		const bool accepted = ca.religion_key == cb.religion_key || (!ca.secondary_religion_key.empty() && ca.secondary_religion_key == cb.religion_key);
		if(!accepted) value -= same_group ? 25000 : 50000;
		if(value > 25000) {
			if(!ca.culture_key.empty() && ca.culture_key == cb.culture_key) value += 50000;
			else if(!ca.culture_group_key.empty() && ca.culture_group_key == cb.culture_group_key) value += 25000;
			if(ca.religion_key == cb.religion_key) value += 50000;
			else if(same_group || accepted) value += 25000;
			if(std::ranges::find(ca.royal_marriages, b) != ca.royal_marriages.end()) value += 50000;
		}
		if(value > 999) out.emplace_back(b, int((value + 500) / 1000));
	}
	// The list keeps 2 x diplomatic_upkeep entries: the adder drops the list's head while it is longer (taken as the
	// lowest values).
	const int keep = std::max(0, int(preview_country_modifier(ca, "diplomatic_upkeep")) * 2);
	std::ranges::sort(out, [](auto const& x, auto const& y) { return x.second > y.second; });
	if(int(out.size()) > keep) out.resize(size_t(keep));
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
// factor toward human targets and the defender-of-the-faith terms. The wanted provinces are the mission term and the
// province score (preview_ai_province_score), as conquer_prov holds them.
// with_vassal = false: the rebuilt list alone, as the befriend builder reads it (it runs after the rebuild, which clears
// the previous additions; inferred from the name RebuildEnemyList and the order of the AI's monthly passes).
inline std::vector<std::pair<unsigned, int>> preview_ai_enemy_antagonism(preview_catalog const& catalog, std::vector<int> const& provinces, unsigned a,
		bool with_vassal = true) {
	std::vector<std::pair<unsigned, int>> out;
	const size_t n = catalog.countries.size();
	if(!a || a >= n) return out;
	auto const& ca = catalog.countries[a];
	std::vector<int64_t> s(n, 0);
	std::vector<uint8_t> flag(n, 0);
	// conquer_prov (+0x98) holds both the mission entries and the province score's (FUN_140187ad0); RebuildEnemyList sums
	// the whole list. MERCATOR_AI_MISSION_TARGETS_ONLY=1 leaves the score out (the earlier behaviour, for comparison).
	static const bool mission_only = std::getenv("MERCATOR_AI_MISSION_TARGETS_ONLY") != nullptr;
	std::vector<std::pair<uint16_t, int>> wanted = ca.ai_wanted;
	if(!mission_only) wanted.insert(wanted.end(), ca.ai_scored.begin(), ca.ai_scored.end());
	for(auto const& [p, value] : wanted) {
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
	// The befriend builder adds the vassal score's conquest-route value to the antagonize map after the rebuild
	// (FUN_14018c8f0 at ai_strategy.cpp:4664; eu4_preview_ai_vassalize.hpp keeps it).
	if(with_vassal) for(auto const& [t, v] : ca.ai_vassal_antagonize) {
		auto it = std::ranges::find_if(out, [&](auto const& e) { return e.first == t; });
		if(it == out.end()) out.push_back({t, v}); else it->second += v;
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
// - on a's side x 0.9 for a human country (the gamestate table +0x1d48).
// Sums: land strength (FUN_14093c790, +0x96c0) and naval strength (FUN_14036e7a0, +0x9968) times w.
// L = a's own land / (a's own land + t's side land) (the +0x12d8 slot, i.e. +0x96c0 of a); N = a's side land / both
// sides' land. r = (4 N + L) / 5 (DAT_141dc17d8 4, DAT_141dc17f4 5); L below 0.2 (DAT_141dc1540) fails.
// Possible when r reaches 0.6, or 0.45 when weak (manpower below half its maximum, unless N >= 0.75 (DAT_141dc15b4)
// and L >= 0.5); then ai_militarist -0.03, ai_capitalist +0.05, ai_diplomat +0.1. Easy: r >= 0.8 and L >= 0.7.
// - x max(0.2, 1 - loans / FUN_14033eb70) (debt), x (1 - war exhaustion x 0.015), x 0.8 (enemy) / 0.5 (ally) when at
//   war (+0x289b); the x 0.9 for the rebel threat (+0x1988) is not modelled.
// Not ported (no inputs; noted in docs/UNATTENDED_REPORT_2026-12-09.md): the +0x494 scaling, the sides flag F (the emperor and
// independence cases, 9 N + L over 10, the random -0.04 / -0.6), the plan re-check -0.02 and the weak flag's
// war-exhaustion and FUN_1407ac7f0 branches.
struct preview_war_feasibility {
	double L = 0, N = 0, r = 0; int naval_share = 0; bool possible = false, easy = false;
	// For MERCATOR_AI_WAR_DEBUG: the side sums, the counts of weighted countries and the largest enemy contribution.
	float our_land = 0, their_land = 0, own = 0, top_enemy_land = 0; int ours = 0, theirs = 0; unsigned top_enemy = 0;
};
inline preview_war_feasibility preview_ai_war_feasibility(preview_catalog const& catalog, std::vector<std::vector<uint16_t>> const& owned,
		unsigned a, unsigned t, glm::vec2 map_size) {
	preview_war_feasibility f;
	if(!a || !t || a >= catalog.countries.size() || t >= catalog.countries.size()) return f;
	const bool coalition = !preview_coalition_casus_belli(catalog, a, t, int((catalog.start_days + catalog.today) / 365)).empty();
	const auto [ours, theirs] = preview_war_sides(catalog, a, t, &owned, coalition);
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
			b = 1.3 - std::clamp(std::max(0.0, k.liberty_desire), catalog.defines.get("NCountry.MIN_LIBERTY_DESIRE", 0.0),
				catalog.defines.get("NCountry.MAX_LIBERTY_DESIRE", 100.0)) * 0.01;
			b = b < 0.2 ? 0.2 : std::min(1.0, b);
		} else b = enemy ? 0.9 : 0.7;
		const auto mine = preview_border_provinces(catalog, owned, x);
		const int d = std::max(preview_border_distance(catalog, mine, border_a, map_size), preview_border_distance(catalog, mine, border_t, map_size));
		const int overseas = catalog.defines.get_int("NCountry.OVERSEAS_DISTANCE", 150);
		const double steps = overseas > 0 ? double(d / overseas + 1) : -1.0;
		b = enemy ? b / steps : (b / steps + b) * 0.5;
		// Debt: t = max(0.2, 1 - loans (+0xde8) / FUN_14033eb70), the latter max(3, floor(monthly income / one loan's
		// monthly interest) + 1) (the same helper as the building spender's gate, eu4_preview_ai_buildings.hpp).
		double debt = 1.0;
		if(!k.military.loans.empty()) {
			const double income = k.economy.monthly_tax + k.economy.monthly_production + k.economy.monthly_gold +
				(x < catalog.country_trade_income.size() ? catalog.country_trade_income[x] : 0.0);
			const double monthly_interest = std::floor(preview_loan_size(catalog, x)) * preview_interest_rate(catalog, k) / 100.0 / 12.0;
			const double affordable = monthly_interest > 0 ? std::max(3.0, std::floor(income / monthly_interest) + 1.0) : 3.0;
			debt = std::max(0.2, 1.0 - double(k.military.loans.size()) / affordable);
		}
		// War exhaustion (+0xd10): x (1 - WE x 0.015).
		b *= (1.0 - k.war_exhaustion * 0.015) * debt;
		// At war (+0x289b): x 0.8 counted for the enemy, x 0.5 for the actor's side. (The exe's x 0.9 is for the rebel
		// threat +0x1988, the strength of rebel armies in the country's provinces, which Mercator does not track.)
		if(at_war(x)) b *= enemy ? 0.8 : 0.5;
		if(!enemy && (preview_human(catalog, x, catalog.player) || x == catalog.rolled_player)) b *= 0.9;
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
		if(v < 0) {
			their_land -= land * float(v); their_navy -= navy * float(v); ++f.theirs;
			if(-land * float(v) > f.top_enemy_land) { f.top_enemy_land = -land * float(v); f.top_enemy = x; }
		} else { our_land += land * float(v); our_navy += navy * float(v); ++f.ours; }
	}
	const float own = float(preview_ai_land_strength(catalog, a));
	f.our_land = our_land; f.their_land = their_land; f.own = own;
	f.L = own / (own + their_land);
	f.N = our_land / (their_land + our_land);
	f.naval_share = int(std::floor(our_navy * 1000.f + 0.5f)) + int(std::floor(their_navy * 1000.f + 0.5f)) == 0 ? 0
		: int(int64_t(std::floor(our_navy * 1000.f + 0.5f)) * 1000 / (int64_t(std::floor(our_navy * 1000.f + 0.5f)) + int64_t(std::floor(their_navy * 1000.f + 0.5f))));
	auto const& ca = catalog.countries[a];
	const bool weak = !(ca.military.manpower >= ca.economy.max_manpower / 2.0 || (f.N >= 0.75 && f.L >= 0.5));
	if(f.L < 0.2) return f;
	f.r = (f.N * 4.0 + f.L) / 5.0;
	double threshold = weak ? 0.45 : 0.6;
	if(ca.ai_personality == "ai_militarist"sv) threshold -= 0.03;
	else if(ca.ai_personality == "ai_capitalist"sv) threshold += 0.05;
	else if(ca.ai_personality == "ai_diplomat"sv) threshold += 0.1;
	f.possible = f.r >= threshold;
	f.easy = f.possible && f.r >= 0.8 && f.L >= 0.7;
	return f;
}
// The AI's war decisions (eu4.exe's diplomacy tick FUN_14013d4c0, the target pass FUN_14013b810 / FUN_1401340c0, the war
// evaluation FUN_14012e160 and the plan FUN_14018fa00; docs/EU4_AI_TRACE.md "How the war evaluation becomes a
// declaration"). Each AI country on its diplomacy tick (preview_ai_diplomacy_schedule):
// - roll = a draw % 10000 against war = AGGRESSIVENESS (200) and easy = war + AGGRESSIVENESS_BONUS_EASY_WAR (300);
//   ai_diplomat x 0.5 both, ai_capitalist war / 1.5 and bonus / 1.25, ai_militarist x 1.5 both. Above war, only an easy
//   war is wanted.
// - With a plan: after 2 months (60 days), the feasibility is checked again (dropped when it fails, or the target is
//   under truce or already at war with it) and the war is declared (preview_declare_war picks the casus belli).
// - Without one, the war evaluation's exits for the actor: overextension above 50%; manpower below 25% of
//   its maximum unless easy; more than 4 loans, or more than 1 when not easy; already at war (FUN_1401340c0's gate on
//   +0x289b, before the evaluation; the plan is dropped too). Subjects evaluate too: against a target whose overlord
//   differs from theirs only an ai_militarist does (FUN_14012e160), and their subject type's can_fight limits the
//   targets (preview_ai_can_declare).
// - Each target with antagonism (preview_ai_enemy_antagonism) that is not under truce, an ally, the actor's subject or
//   overlord, and that the actor has a casus belli on (FUN_1401340c0's first exit): s = antagonism + 200; / 8 beyond
//   DIPLOMATIC_INTEREST_DISTANCE (150) of border distance; same religion x 0.75, another religion group x 2;
//   ai_militarist x 1.3, ai_diplomat x 0.5. The best s whose
//   feasibility (preview_ai_war_feasibility) is possible (easy when wanted) becomes the plan.
// Not ported, each taken as neutral (docs/UNATTENDED_REPORT_2026-12-09.md): the x 10 factors of +0x2891 and +0x1fc8, the
// ruler personalities' war_chance_multiplier (+0x1280's list, +0x498), occupation, karma, revolts,
// opinion and the relation terms of the score, the feasibility factor FUN_14010f1e0, the emperor's cases, the
// 120-day relation wait and the plan's spy reveal.
// The diplomacy tick's schedule (the minister, ai_minister.cpp): the base AI module (FUN_1400e4050) starts its countdown
// (+0x20) at 0 and its daily slot (FUN_1400e4890) runs the tick (vtable +0x60, FUN_14013d4c0) when the countdown, lowered
// by one each day the module is active, reaches 0. The minister's activation (FUN_140129b00) sets it active (+0x30) and the
// countdown to 1 + roll % 5, and each tick sets it to 10 + roll % 15 (FUN_14013d4c0's first line). The tick runs the
// alliance offers (preview_ai_alliance_day, through the pass FUN_14013b810 and the executor FUN_14012b1f0) and the war
// decision (preview_ai_war_day). (EU4's observer run formed 143 alliances on 1444.11.12 - 16, the first five days.)
inline void preview_ai_diplomacy_schedule(preview_catalog& catalog, unsigned player, std::mt19937& dice) {
	for(unsigned a = 1; a < catalog.countries.size(); ++a) {
		auto& ca = catalog.countries[a];
		ca.ai_diplomacy_due = false;
		if(!ca.owned || preview_human(catalog, a, player)) continue;
		if(ca.ai_diplomacy_next == 0) { ca.ai_diplomacy_next = preview_day(catalog.today + 1 + dice() % 5); continue; }
		if(catalog.today < ca.ai_diplomacy_next) continue;
		ca.ai_diplomacy_next = preview_day(catalog.today + 10 + dice() % 15);
		ca.ai_diplomacy_due = true;
	}
}
// Whether a may declare war on t: eu4.exe's declaration check FUN_140508db0, which the AI's tick runs before it posts
// a planned declaration (docs/EU4_AI_TRACE.md "How the war evaluation becomes a declaration"). Ported refusals:
// - CANNOT_DECLARE_WAR_FIRST_MONTH: before the game start + NDiplomacy.DAYS_TO_DECLARE_WAR (taken as the run's start);
// - NO_WAR_WHEN_REGENCY: a regency council (the exceptions behind FUN_140a6ad70, FUN_1403d79f0 +0x118 and the
//   government flag +0xf30 +0x58b are not identified);
// - IS_BANKRUPT: within NEconomy.BANKRUPTCY_DURATION years (x 8760 hours) of the last bankruptcy;
// - NO_WAR_WITH_SUBJECT_OF_SUBJECTS: t's overlord's top overlord is a, t's overlord is not;
// - ATWARWITHUS / truce (WEUNCONDITIONALLYSURRENDERED), NO_WAR_ALLIED: checked by the caller;
// - NO_WAR_FIGHTING_WAR_TOGETHER: a and t share a side of a war (relation +0x1c), unless t is a's overlord;
// - NO_WAR_TRANSFER_TRADE_POWER: either transfers trade power to the other (when each is independent or FUN_1402f1c90);
// - IS_GUARANTEE_NO_WAR: a guarantees t;
// - JOINED_RECENT_WAR: a is in a war that began less than a calendar month ago (FUN_1414c8030(today, -1));
// - NO_WAR_ALLIED_OVERLORD: a is allied with t's overlord or with that overlord's top overlord;
// - a subject: its subject type's can_fight.
// Not ported (no inputs): trade leagues, steering trade, the empire's internal peace and its first months, liberty
// desire limits (subjects do not plan wars), troops abroad as a vassal, independence wars, FUN_1402f1590, FUN_1404ebdb0
// and the war goal's own check FUN_14050a0a0.
inline bool preview_ai_can_declare(preview_catalog const& catalog, unsigned a, unsigned t) {
	if(!a || !t || a >= catalog.countries.size() || t >= catalog.countries.size()) return false;
	auto const& ca = catalog.countries[a];
	auto const& ct = catalog.countries[t];
	auto const& d = catalog.defines;
	if(int(catalog.today) < d.get_int("NDiplomacy.DAYS_TO_DECLARE_WAR", 30)) return false;
	if(ca.regency) return false;
	if(ca.last_bankruptcy != INT_MIN && int(catalog.today) - ca.last_bankruptcy < int(d.get("NEconomy.BANKRUPTCY_DURATION", 5.0) * 365.0)) return false;
	const auto top_overlord = [&](unsigned c) {
		for(int guard = 0; guard < 16 && c < catalog.countries.size() && catalog.countries[c].overlord; ++guard) c = catalog.countries[c].overlord;
		return c;
	};
	const auto allied = [&](unsigned x) { return x && std::ranges::find(ca.allies, x) != ca.allies.end(); };
	if(ct.overlord && ct.overlord != a && top_overlord(ct.overlord) == a) return false;
	for(auto const& w : catalog.wars) {
		const bool a_att = std::ranges::find(w.attackers, a) != w.attackers.end(), a_def = std::ranges::find(w.defenders, a) != w.defenders.end();
		if(!a_att && !a_def) continue;
		const bool t_att = std::ranges::find(w.attackers, t) != w.attackers.end(), t_def = std::ranges::find(w.defenders, t) != w.defenders.end();
		if(((a_att && t_att) || (a_def && t_def)) && ca.overlord != t) return false;
	}
	if(!ca.overlord && !ct.overlord && ((ca.transfer_trade_to == t && t) || (ct.transfer_trade_to == a && a))) return false;
	if(std::ranges::find(ct.guaranteed_by, a) != ct.guaranteed_by.end()) return false;
	// A calendar month back from today (365-day years, no leap days): the previous month's day, clamped to its length.
	{
		static constexpr std::array<int, 12> lengths{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
		const int doy = (catalog.start_days + int(catalog.today)) % 365;
		int month = 0, day = doy;
		while(month < 11 && day >= lengths[month]) day -= lengths[month++];
		const int previous = lengths[(month + 11) % 12];
		const int back = day + 1 > previous ? day + 1 : previous;
		for(auto const& w : catalog.wars)
			if(int(w.start) > int(catalog.today) - back &&
				(std::ranges::find(w.attackers, a) != w.attackers.end() || std::ranges::find(w.defenders, a) != w.defenders.end()))
				return false;
	}
	if(ct.overlord && (allied(ct.overlord) || allied(top_overlord(ct.overlord)))) return false;
	// A subject attacks only whom its subject type's can_fight lists (common/subject_types through the mod overlay:
	// independent_nations, same_overlord and other_overlord types, "all" for any); its own overlord (an independence war)
	// is not planned here. Where FUN_140508db0 tests it is not traced.
	if(ca.overlord) {
		if(t == ca.overlord) return false;
		const auto rules = catalog.subject_relations_allowed.find(ca.subject_type);
		if(rules == catalog.subject_relations_allowed.end()) return false;
		auto const& fight = rules->second.fight;
		const auto listed = [&](std::vector<std::string> const& list) {
			return std::ranges::any_of(list, [&](auto const& type) { return type == "all"sv || type == ct.subject_type; });
		};
		if(!ct.overlord ? !fight.independent : ct.overlord == ca.overlord ? !listed(fight.same) : !listed(fight.other)) return false;
	}
	return true;
}
inline int64_t preview_ai_manpower_strength(preview_country const& k);
struct preview_ai_war_inputs {
	std::vector<std::vector<uint16_t>> owned;
	preview_threat_map threat;
	bool ready = false;
};
inline void preview_ai_war_day(preview_catalog& catalog, unsigned player, glm::vec2 map_size, std::mt19937& dice) {
	catalog.map_size = map_size;
	const size_t n = catalog.countries.size();
	preview_ai_war_inputs in;
	const auto inputs = [&]() -> preview_ai_war_inputs& {
		if(!in.ready) {
			in.owned.assign(n, {});
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p)
				if(catalog.owners[p] && catalog.owners[p] < n && catalog.province_profiles[p].kind == preview_province_kind::land) in.owned[catalog.owners[p]].push_back(uint16_t(p));
			in.threat = preview_threat_inputs(catalog);
			in.ready = true;
		}
		return in;
	};
	// The war evaluation (FUN_14012e160) also waits NAI.MIN_DAYS_AFTER_TRUCE_ENDS (5; 141fc232c x 24 hours) past the truce's
	// end (FUN_140a6fd50) before it considers the target.
	const auto after_truce = preview_day(std::max(0, int(catalog.defines.get("NAI.MIN_DAYS_AFTER_TRUCE_ENDS", 5.0))));
	const auto truce = [&](unsigned a, unsigned b) {
		return std::ranges::any_of(catalog.truces, [&](auto const& t) {
			return ((t.first == a && t.second == b) || (t.first == b && t.second == a)) && t.until + after_truce > catalog.today; });
	};
	const auto at_war = [&](unsigned a) {
		return std::ranges::any_of(catalog.wars, [&](auto const& w) {
			return std::ranges::find(w.attackers, a) != w.attackers.end() || std::ranges::find(w.defenders, a) != w.defenders.end(); });
	};
	const int year = int((catalog.start_days + catalog.today) / 365);
	// MERCATOR_AI_WAR_DEBUG: counts of each step, written to stderr every 30 days.
	static const bool debug = std::getenv("MERCATOR_AI_WAR_DEBUG") != nullptr;
	static std::array<long, 10> count{};
	if(debug && catalog.today % 30 == 0)
		std::fprintf(stderr, "ai war: ticks %ld rolled %ld actor-ok %ld antagonism %ld candidates %ld feasible %ld plans %ld declared %ld refused-at-declaration %ld refused-targets %ld\n",
			count[0], count[1], count[2], count[3], count[4], count[5], count[6], count[7], count[8], count[9]);
	for(unsigned a = 1; a < n; ++a) {
		auto& ca = catalog.countries[a];
		if(!ca.owned || preview_human(catalog, a, player) || !ca.ai_diplomacy_due) continue;
		++count[0];
		if(ca.ai_war_plan) {
			const unsigned t = ca.ai_war_plan;
			if(catalog.today < ca.ai_war_plan_day + 60) continue;
			ca.ai_war_plan = 0;
			// The tick drops the plan while the country is at war (country +0x289b, the flag FUN_14009a3f0 returns), unless
			// the target is its +0x18f0 country (an overlord; subjects plan no wars here).
			if(t >= n || !catalog.countries[t].owned || truce(a, t) || preview_at_war(catalog, a, t) || at_war(a)) continue;
			if(!preview_ai_war_feasibility(catalog, inputs().owned, a, t, map_size).possible) continue;
			if(!preview_ai_can_declare(catalog, a, t)) { ++count[8]; continue; }
			preview_declare_war(catalog, a, t);
			++count[7];
			continue;
		}
		const unsigned roll = dice() % 10000;
		double war = catalog.defines.get("NAI.AGGRESSIVENESS", 200.0), bonus = catalog.defines.get("NAI.AGGRESSIVENESS_BONUS_EASY_WAR", 300.0);
		if(ca.ai_personality == "ai_diplomat"sv) { war *= 0.5; bonus *= 0.5; }
		else if(ca.ai_personality == "ai_capitalist"sv) { war /= 1.5; bonus /= 1.25; }
		else if(ca.ai_personality == "ai_militarist"sv) { war *= 1.5; bonus *= 1.5; }
		// The treasury factor (FUN_14012e160, literals DAT_141dc1938 1000, DAT_141dc17f4 5, DAT_141dc18d0 120, cap
		// DAT_141d99d90 3): f = min(3, treasury / ((monthly income + 5) x 120) + 1), the income being the ledger's slots
		// without 7, 9 - 14 and 17 (one-off income: loans, events, spoils); here tax, production, gold and trade. The roll
		// is compared with int(war x f) and int((war + bonus) x f): savings make a war more likely to be wanted.
		const double income = ca.economy.monthly_tax + ca.economy.monthly_production + ca.economy.monthly_gold +
			(a < catalog.country_trade_income.size() ? catalog.country_trade_income[a] : 0.0);
		const float treasury_factor = std::min(3.0f, float(ca.military.treasury) / ((float(income) + 5.0f) * 120.0f) + 1.0f);
		if(int(roll) >= int(float(int(war + bonus)) * treasury_factor)) continue;
		const bool want_easy = int(roll) >= int(float(int(war)) * treasury_factor);
		++count[1];
		// Subjects evaluate wars too (EU4 study 1445 - 1477: 40 of 208 wars are a subject attacking another subject of its
		// overlord, the Japanese daimyos, and 6 a subject attacking others); whom they may attack is the subject type's
		// can_fight (preview_ai_can_declare).
		if(ca.overextension > 50.0) continue;
		// The evaluation's exits (FUN_14012e160, its log lines "Checking stability...", "Checking current regiments...",
		// "Checking manpower...", "Checking loans...", "Checking war exhaustion..."). They are skipped only under the flag
		// local_938 (a government mechanic's value: FUN_14009a4c0 with +0xfc8 >= 75000, or FUN_1407ac7f0 with
		// FUN_140362990 < 40000; not identified, taken as clear), not by the roll: an easy war is held to them too.
		// - Stability (+0xbd8) below FUN_1400cfb50(0.0) (XMM1 cleared at 0x14012f0f7).
		if(ca.stability < 0) continue;
		// FUN_1401340c0 evaluates no target while the country is at war (+0x289b), easy or not, but its +0x18f0 country
		// (the overlord: subjects are left out above).
		if(at_war(a)) continue;
		// - War exhaustion (+0xd10) above 2999 thousandths, and global_unrest (modifier 0xb, FUN_1408e6bd0) above 2999.
		if(ca.war_exhaustion >= 3.0 || preview_country_modifier(ca, "global_unrest") >= 3.0) continue;
		// - Regiments, manpower and loans are checked only when the actor's strength with its allies (+0x96d0,
		//   FUN_14093ca70 with the flag: allies at half, subjects in full - the relation's +0x121 condition is not
		//   identified, every subject is counted) is at least DAT_141fd3868 (1.25 in 17.15) x the target's own (+0x96c8):
		//   fewer than 20 regiments (FUN_140d721c0 x 1000 < 20000) with an army (FUN_14034a0b0) below half the force limit;
		//   manpower below 250 thousandths of its maximum; more than 4 loans, or more than 1 in the easy band (local_947).
		bool short_of_men = false;
		{
			int regiments = 0;
			for(auto const& army : catalog.armies) if(army.owner == a && !army.navy) regiments += int(army.units.size());
			short_of_men = (regiments < 20 && double(regiments) < ca.economy.land_force_limit / 2.0) ||
				ca.military.manpower < 0.25 * ca.economy.max_manpower || ca.military.loans.size() > 4 || (want_easy && ca.military.loans.size() > 1);
		}
		int64_t with_allies = preview_ai_manpower_strength(ca);
		if(short_of_men) {
			for(const auto ally : ca.allies) if(ally < n && ally != a) with_allies += preview_ai_manpower_strength(catalog.countries[ally]) / 2;
			for(unsigned x = 1; x < n; ++x) if(x != a && catalog.countries[x].owned && catalog.countries[x].overlord == a) with_allies += preview_ai_manpower_strength(catalog.countries[x]);
		}
		// Cities (country +0x1fc8: provinces with the city bit 0x10 at +0x958, set when a colony completes).
		std::vector<int> cities;
		const auto city_count = [&](unsigned c) {
			if(cities.empty()) {
				cities.assign(n, 0);
				auto const& owned = inputs().owned;
				for(size_t c2 = 0; c2 < n && c2 < owned.size(); ++c2) cities[c2] = int(owned[c2].size());
				for(auto const& col : catalog.colonies)
					if(col.owner < n && col.province < catalog.owners.size() && catalog.owners[col.province] == col.owner) --cities[col.owner];
			}
			return cities[c];
		};
		++count[2];
		auto& m = inputs();
		const auto border_a = preview_border_provinces(catalog, m.owned, a);
		std::vector<std::pair<double, unsigned>> targets;
		for(auto const& [t, value] : preview_ai_enemy_antagonism(catalog, m.threat.provinces, a)) {
			++count[3];
			auto const& ct = catalog.countries[t];
			if(!ct.owned || t == a || ct.overlord == a || ca.overlord == t || truce(a, t) || preview_at_war(catalog, a, t)) continue;
			if(std::ranges::find(ca.allies, t) != ca.allies.end()) continue;
			// FUN_14012e160's first test: when actor and target both have an overlord and the two differ, only an
			// ai_militarist actor goes on (the strategy's personality, strcmp "ai_militarist").
			if(ca.overlord && ct.overlord && ca.overlord != ct.overlord && ca.ai_personality != "ai_militarist"sv) continue;
			// The war evaluation builds the declaration and checks it (FUN_140500480, FUN_14050a0a0 -> FUN_140508db0).
			if(!preview_ai_can_declare(catalog, a, t)) { ++count[9]; continue; }
			if(short_of_men && with_allies >= preview_ai_manpower_strength(ct) * 40960 / 32768) continue;
			bool cb = false;
			std::string const* cb_key = nullptr;
			for(auto const& key : catalog.cb_order)
				if(preview_has_casus_belli(catalog, a, t, key, year) == true) { cb = true; cb_key = &key; break; }
			if(debug) {
				int claims = 0;
				for(const size_t p : preview_provinces_of(catalog.owners, t, catalog.province_profiles.size()))
					if(catalog.owners[p] == t && std::ranges::find(catalog.province_profiles[p].claim_countries, a) != catalog.province_profiles[p].claim_countries.end()) ++claims;
				const auto conquest = preview_has_casus_belli(catalog, a, t, "cb_conquest", year);
				std::fprintf(stderr, "ai war cb %s -> %s %s claims %d conquest %d in_order %d\n", ca.tag.c_str(), catalog.countries[t].tag.c_str(),
					cb_key ? cb_key->c_str() : "none", claims, conquest ? int(*conquest) : -1, int(std::ranges::count(catalog.cb_order, std::string("cb_conquest"))));
			}
			// FUN_1401340c0 returns at once unless the relation's casus-belli object reports one (FUN_140a67200, vtable +0x18);
			// the one exception, the actor's overlord on another continent (+0x18f0, FUN_1409fabe0), does not arise here
			// (subjects plan no independence wars). EU4's study game: none of its 232 wars of 1444-1480 without a casus belli.
			if(!cb) continue;
			const int distance = preview_border_distance(catalog, border_a, preview_border_provinces(catalog, m.owned, t), map_size);
			// Transport capacity (FUN_14012e160, "Checking transport capacity..."): for a target the actor does not border
			// (border distance +0x23b0 not 0, FUN_14011ed20) both need a cored coastal province (+0x1c74), and the actor's
			// fleets need transports (FUN_140d73290: one for each ship of category 6, FUN_140ae1a40) at least the smaller
			// side's regiments (FUN_140d721c0) / 5, held within 5 - 15. Left out: the war goal types 1 and 3's adjacency
			// test (FUN_140d9b890) and the army path search (FUN_14014cc10 / FUN_14014e3d0); the overlord, emperor and
			// independence cases that skip the check do not arise here.
			if(distance > 0) {
				if(a >= m.threat.ports.size() || t >= m.threat.ports.size() || m.threat.ports[a] < 1 || m.threat.ports[t] < 1) continue;
				int regiments_a = 0, regiments_t = 0, transports = 0;
				for(auto const& army : catalog.armies) {
					if(army.owner != a && army.owner != t) continue;
					if(!army.navy) (army.owner == a ? regiments_a : regiments_t) += int(army.units.size());
					else if(army.owner == a)
						for(auto const& ship : army.units)
							transports += ship.type < catalog.unit_types.size() && catalog.unit_types[ship.type].kind == "transport"sv;
				}
				if(transports < std::clamp(std::min(regiments_a, regiments_t) / 5, 5, 15)) continue;
			}
			double s = double(value) + 200.0; // + 200 for the casus belli
			if(distance > catalog.defines.get_int("NAI.DIPLOMATIC_INTEREST_DISTANCE", 150)) s = double(int(s) / 8);
			if(ct.religion_key == ca.religion_key) s *= 0.75;
			else if(catalog.religion_group_of(ct.religion_key) != catalog.religion_group_of(ca.religion_key)) s *= 2.0;
			if(ca.ai_personality == "ai_militarist"sv) s *= 1.3;
			else if(ca.ai_personality == "ai_diplomat"sv) s *= 0.5;
			if(s > 0) { targets.push_back({s, t}); ++count[4]; }
		}
		std::ranges::sort(targets, [](auto const& l, auto const& r) { return l.first != r.first ? l.first > r.first : l.second < r.second; });
		for(auto const& [s, t] : targets) {
			const auto f = preview_ai_war_feasibility(catalog, m.owned, a, t, map_size);
			if(debug) {
				int armies = 0, regiments = 0; double strength = 0;
				for(auto const& army : catalog.armies) if(army.owner == a && !army.navy) { ++armies; regiments += int(army.units.size()); for(auto const& r : army.units) strength += r.strength; }
				std::fprintf(stderr, "ai war candidate %s -> %s s %.0f easy-wanted %d L %.3f N %.3f r %.3f possible %d easy %d | armies %d regiments %d strength %.2f land %.3f morale %.2f day %d | sides %d/%d land %.1f/%.1f top %s %.1f\n",
					ca.tag.c_str(), catalog.countries[t].tag.c_str(), s, int(want_easy), f.L, f.N, f.r, int(f.possible), int(f.easy), armies, regiments, strength,
					preview_ai_land_strength(catalog, a), preview_max_morale(ca, false), int(catalog.today),
					f.ours, f.theirs, f.our_land, f.their_land, f.top_enemy && f.top_enemy < catalog.countries.size() ? catalog.countries[f.top_enemy].tag.c_str() : "-", f.top_enemy_land);
			}
			// FUN_140131340's "Checking easy war..." branch (param 4, local_947: a roll in the easy band): unless the target
			// is one of the actor's historical rivals (+0x2178; game rule +0x2150 +0x34 is 0 in the study game), the war
			// needs N >= 0.75 (DAT_141dc15b4), L >= 0.5 and, when the actor's cities / 3 are fewer than the target's, N >=
			// 0.85 (DAT_141dc15dc); then the usual ratio test. Not ported: the bypass for a target with FUN_14040d2b0 (a DLC,
			// religion +0x58b and government attribute test) that the actor lacks. The r >= 0.8 and L >= 0.7 test
			// (param 5) belongs to rolls above the easy band, which are not evaluated here.
			if(want_easy && std::ranges::find(ca.historical_rivals, catalog.countries[t].tag) == ca.historical_rivals.end() &&
					(f.N < 0.75 || f.L < 0.5 || (city_count(a) / 3 < city_count(t) && f.N < 0.85)))
				continue;
			if(!f.possible) continue;
			++count[5]; ++count[6];
			ca.ai_war_plan = t;
			ca.ai_war_plan_day = catalog.today;
			break;
		}
	}
}
// The AI's war enthusiasm, its willingness to make peace (eu4.exe FUN_140370bb0; the tooltip lines DIPLO_WAR_*). Above 0 the
// country is willing; the defines are defines.lua's PEACE_* (fixed point x 1000 in the exe; each term truncated to whole
// points as the exe's integer arithmetic does). For country c in war w, on c's side:
// - force balance (war leader only): (0.25 N + 0.75 L - 1) x 100 x PEACE_FORCE_BALANCE_FACTOR (0.2), L the side's land
//   strength (preview_ai_land_strength, each sum from 1) over the other side's, held in [0, 3], N the navies' in
//   [0.2, 2] (constants 141fd2e18 / 141fd2e68); the countries at war with c in other wars count x
//   PEACE_OTHER_WAR_FORCE_BALANCE_MULT (0.5) for the other side, those at war with the other leader for c's side;
// - war exhaustion x PEACE_WAR_EXHAUSTION_FACTOR (1), + (WE - PEACE_HIGH_WAR_EXHAUSTION_THRESHOLD 10) x
//   PEACE_HIGH_WAR_EXHAUSTION_FACTOR (2) above it; halved for the war leader (a coalition war: / 10, not modelled);
// - desperation: the share of c's provinces the enemy controls x PEACE_DESPERATION_FACTOR (40) (FUN_1403747b0, not read:
//   taken as that share), halved for the war leader;
// - the casus belli's ai_peace_desire;
// - military strength: manpower m = (manpower + 1) / (max + 1) and sailors s = (sailors + 10) / (max + 10), each in
//   thousandths held at most 1000 (m below 50 counts 0): m / 100 - 5, doubled below 250; s the same, below 50 -10;
//   x PEACE_ALLY_MILITARY_STRENGTH_MULT (2) for an ally; subtracted;
// - PEACE_CAPITAL_FACTOR (5) while c controls its capital; subtracted;
// - an ally (not the side's leader): - PEACE_ACCEPTANCE_NON_BELLIGERENT (10), and - its side's war score x
//   PEACE_ALLY_WARSCORE_MULT (0.5) when positive;
// - time: t = (PEACE_TIME_MONTHS 60 - months at war, at most PEACE_TIME_MAX_MONTHS 600) x PEACE_TIME_EARLY_FACTOR (0.75)
//   while positive, else x PEACE_TIME_LATE_FACTOR (1); with S the sum above, the result is S - max(t, 0) when S >= 1,
//   else S - t when S <= t, else 1.
// - war direction: the war's quarter direction (war +0x190, preview_war_direction_day) for c's side x
//   PEACE_WAR_DIRECTION_FACTOR (0.5), x PEACE_WAR_DIRECTION_WINNING_MULT (5) when positive; subtracted;
// - an ally's terms are multiplied by the PEACE_ALLY_*_MULT defines (force balance 0, war direction 0, war exhaustion,
//   desperation, capital and time 1, military strength 2).
// Taken as 0 (not modelled in Mercator): battles in progress (PEACE_BATTLE_RELUCTANCE),
// rebels (PEACE_REBELS_FACTOR), coalitions, the call for peace, the human player's terms, the panic swing, independence
// wars; PEACE_BASE_RELUCTANCE and PEACE_WARGOAL_FACTOR are 0 in defines.lua.
inline int preview_ai_war_enthusiasm(preview_catalog const& catalog, preview_catalog::war const& war, unsigned c) {
	const bool attacking = std::ranges::find(war.attackers, c) != war.attackers.end();
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	if(ours.empty() || theirs.empty() || c >= catalog.countries.size()) return -100;
	auto const& k = catalog.countries[c];
	const bool leader = ours.front() == c;
	const int ws = int(std::lround(preview_war_score(catalog, war, attacking)));
	const auto in = [](std::vector<unsigned> const& v, unsigned x) { return std::ranges::find(v, x) != v.end(); };
	const auto enemies_of = [&](unsigned x) {
		std::vector<unsigned> out;
		for(auto const& w : catalog.wars) {
			if(in(w.attackers, x)) for(const auto e : w.defenders) if(!in(out, e)) out.push_back(e);
			if(in(w.defenders, x)) for(const auto e : w.attackers) if(!in(out, e)) out.push_back(e);
		}
		return out;
	};
	// The PEACE_* defines (NAI, through the mod overlay; the base game's values as fallbacks).
	auto const& d = catalog.defines;
	const auto permille = [&](char const* key, double fallback) { return int(std::lround(d.get(key, fallback) * 1000.0)); };
	const double other_war = d.get("NAI.PEACE_OTHER_WAR_FORCE_BALANCE_MULT", 0.5);
	// Force balance.
	double my_land = 1, my_navy = 1, their_land = 1, their_navy = 1;
	for(const auto x : ours) { my_land += preview_ai_land_strength(catalog, x); my_navy += preview_navy_strength(catalog, x); }
	for(const auto x : theirs) { their_land += preview_ai_land_strength(catalog, x); their_navy += preview_navy_strength(catalog, x); }
	for(const auto x : enemies_of(c)) if(!in(ours, x) && !in(theirs, x)) { their_land += other_war * preview_ai_land_strength(catalog, x); their_navy += other_war * preview_navy_strength(catalog, x); }
	for(const auto x : enemies_of(theirs.front())) if(!in(ours, x) && !in(theirs, x)) { my_land += other_war * preview_ai_land_strength(catalog, x); my_navy += other_war * preview_navy_strength(catalog, x); }
	const double L = std::clamp(my_land / their_land, 0.0, 3.0), N = std::clamp(my_navy / their_navy, 0.2, 2.0);
	int force = int((0.25 * N + 0.75 * L - 1.0) * 100.0 * d.get("NAI.PEACE_FORCE_BALANCE_FACTOR", 0.2));
	// War exhaustion.
	const int we = int(std::lround(k.war_exhaustion * 1000.0));
	int exhaustion = int(int64_t(we) * permille("NAI.PEACE_WAR_EXHAUSTION_FACTOR", 1.0) / 1000 / 1000);
	if(const int high = permille("NAI.PEACE_HIGH_WAR_EXHAUSTION_THRESHOLD", 10.0); we > high)
		exhaustion += int(int64_t(we - high) * permille("NAI.PEACE_HIGH_WAR_EXHAUSTION_FACTOR", 2.0) / 1000 / 1000);
	// Desperation.
	int owned = 0, lost = 0;
	if(auto const* cache = preview_war_cache(); cache && c < cache->owned.size())
		for(auto const& [p, controller] : cache->owned[c]) { ++owned; if(in(theirs, controller)) ++lost; }
	else
		for(const size_t p : preview_provinces_of(catalog.owners, c, catalog.controllers.size()))
			if(catalog.owners[p] == c) { ++owned; if(in(theirs, catalog.controllers[p])) ++lost; }
	int desperation = owned ? int(int64_t(lost) * 1000 / owned * permille("NAI.PEACE_DESPERATION_FACTOR", 40.0) / 1000 / 1000) : 0;
	// Casus belli.
	int cb = 0;
	if(auto const it = catalog.cb_types.find(war.casus_belli); it != catalog.cb_types.end()) cb = it->second.ai_peace_desire;
	// Military strength.
	const int strength_factor = d.get_int("NAI.PEACE_MILITARY_STRENGTH_FACTOR", 10);
	const auto ratio_term = [strength_factor](int r, int low_value) {
		if(r > 1000) r = 1000;
		if(r < 50) return low_value;
		const int t = r * strength_factor / 1000 - 5;
		return r < 250 ? 2 * t : t;
	};
	int manpower_ratio = int((k.military.manpower + 1.0) * 1000.0 / (k.economy.max_manpower + 1.0));
	if(manpower_ratio < 50) manpower_ratio = 0;
	int military = ratio_term(manpower_ratio, -10);
	military += ratio_term(int((k.military.sailors + 10.0) * 1000.0 / (k.economy.max_sailors + 10.0)), -10);
	// Capital.
	int capital_term = k.capital && k.capital < catalog.controllers.size() && catalog.controllers[k.capital] == c ? d.get_int("NAI.PEACE_CAPITAL_FACTOR", 5) : 0;
	// Time.
	const int months = std::min(d.get_int("NAI.PEACE_TIME_MAX_MONTHS", 600), int((catalog.today - std::min(catalog.today, war.start)) * 12 / 365));
	const int left = d.get_int("NAI.PEACE_TIME_MONTHS", 60) - months;
	int time = left * (left >= 0 ? permille("NAI.PEACE_TIME_EARLY_FACTOR", 0.75) : permille("NAI.PEACE_TIME_LATE_FACTOR", 1.0)) / 1000;
	// War direction: the war's quarter direction for c's side x PEACE_WAR_DIRECTION_FACTOR, x
	// PEACE_WAR_DIRECTION_WINNING_MULT when positive (the side gaining); subtracted.
	int direction = int(int64_t(attacking ? war.direction_quarter : -war.direction_quarter) * permille("NAI.PEACE_WAR_DIRECTION_FACTOR", 0.5) / 1000);
	if(direction > 0) direction = int(int64_t(direction) * permille("NAI.PEACE_WAR_DIRECTION_WINNING_MULT", 5.0) / 1000);
	int non_belligerent = 0, ally_score = 0;
	if(leader) { exhaustion /= 2; desperation /= 2; }
	else {
		// An ally's terms x the PEACE_ALLY_*_MULT defines (FUN_140370bb0's non-leader branch).
		const auto ally = [&](int value, char const* key, double fallback) { return int(int64_t(value) * permille(key, fallback) / 1000); };
		force = ally(force, "NAI.PEACE_ALLY_FORCE_BALANCE_MULT", 0.0);
		exhaustion = ally(exhaustion, "NAI.PEACE_ALLY_WAR_EXHAUSTION_MULT", 1.0);
		desperation = ally(desperation, "NAI.PEACE_ALLY_DESPERATION_MULT", 1.0);
		direction = ally(direction, "NAI.PEACE_ALLY_WAR_DIRECTION_MULT", 0.0);
		capital_term = ally(capital_term, "NAI.PEACE_ALLY_CAPITAL_MULT", 1.0);
		time = ally(time, "NAI.PEACE_ALLY_TIME_MULT", 1.0);
		military = ally(military, "NAI.PEACE_ALLY_MILITARY_STRENGTH_MULT", 2.0);
		non_belligerent = d.get_int("NAI.PEACE_ACCEPTANCE_NON_BELLIGERENT", 10);
		ally_score = ws > 0 ? int(int64_t(ws) * permille("NAI.PEACE_ALLY_WARSCORE_MULT", 0.5) / 1000) : 0;
	}
	const int sum = -non_belligerent - ally_score - military - capital_term - force - direction + cb + desperation + exhaustion;
	if(sum >= 1) return sum - std::max(time, 0);
	return sum <= time ? sum - time : 1;
}
// The AI's value of taking province p for `receiver` in a peace deal: eu4.exe's CededProvinceTreaty AI value
// (FUN_1409a8760; the defines named from their loader FUN_14048c940). The exe works in thousandths; read in this order:
// - v = PEACE_TERMS_PROVINCE_BASE_MULT x PEACE_TERMS_BASE_SCORE;
// - 0 when the receiver's governing capacity in use, with the deal, is at or above 1 + GOVERNING_CAPACITY_OVER_PERCENTAGE_
//   TOLERATED of its capacity (FUN_1409a7bd0; here each taken province adds its development, the base cost);
// - neither core nor claim, and not of interest (vtable +0x140: the province's conquer_prov value at least
//   PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD): x PEACE_TERMS_PROVINCE_NO_INTEREST_MULT;
// - the owner's capital: x PEACE_TERMS_PROVINCE_ISOLATED_CAPITAL_MULT;
// - held by a subject of the receiver (the controller's overlord, province +0x470 / country +0x18f0):
//   x PEACE_TERMS_PROVINCE_VASSAL_MULT;
// - n of the province's land neighbours owned by the receiver (FUN_140a1db20), n > 0: x (1 + min(n + 1, 4) x
//   PEACE_TERMS_PROVINCE_REAL_ADJACENT_MULT);
// - the overextension factor f = max(_OVEREXTENSION_MIN_MULT, _MAX_MULT - overextension x _MAX_MULT), 0 at
//   OVEREXTENSION_THRESHOLD or more; the war goal province: f at least 1 and x PEACE_TERMS_PROVINCE_WARGOAL_MULT;
// - a core: x PEACE_TERMS_PROVINCE_CORE_MULT; otherwise x _CLAIM_MULT with a claim, and x f;
// - not adjacent: x PEACE_TERMS_PROVINCE_NO_INTEREST_MULT without core, claim or interest, else x _NOT_ADJACENT_MULT;
// - in the deal (FUN_140979a40): x PEACE_TERMS_CB_MULT when the war goal allows the province.
// Not identified, so left out: the x STRATEGY_MULT case (FUN_140a0eff0 / FUN_140a0ee20), sea adjacency
// (FUN_140a1d330), the reachability exit (FUN_140382930), the karma and overlord-capital cases and the x 50 of
// province 1020 (a vanilla province id, left out on purpose).
inline double preview_ai_province_term_value(preview_catalog const& catalog, preview_catalog::war const& war, unsigned receiver, uint16_t p,
		double governing_load, bool attacking) {
	if(!receiver || receiver >= catalog.countries.size() || p >= catalog.province_profiles.size()) return 0.0;
	auto const& d = catalog.defines;
	auto const& r = catalog.countries[receiver];
	auto const& profile = catalog.province_profiles[p];
	double v = d.get("NAI.PEACE_TERMS_PROVINCE_BASE_MULT", 1.0) * d.get("NAI.PEACE_TERMS_BASE_SCORE", 10.0);
	const double capacity = preview_governing_capacity(r);
	if(capacity > 0 && governing_load >= capacity * (1.0 + d.get("NAI.GOVERNING_CAPACITY_OVER_PERCENTAGE_TOLERATED", 0.5))) return 0.0;
	const auto has = [](std::vector<unsigned> const& v, unsigned x) { return std::ranges::find(v, x) != v.end(); };
	const bool core = has(profile.core_countries, receiver), claim = has(profile.claim_countries, receiver);
	int wanted = 0;
	for(auto const* list : {&r.ai_wanted, &r.ai_scored})
		for(auto const& [q, value] : *list) if(q == p) wanted += value;
	const bool interest = wanted >= d.get_int("NAI.PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD", 1);
	const unsigned owner = p < catalog.owners.size() ? catalog.owners[p] : 0u;
	const unsigned controller = p < catalog.controllers.size() ? catalog.controllers[p] : 0u;
	if(!core && !claim && !interest) v *= d.get("NAI.PEACE_TERMS_PROVINCE_NO_INTEREST_MULT", 0.0);
	if(owner && owner < catalog.countries.size() && catalog.countries[owner].capital == p) v *= d.get("NAI.PEACE_TERMS_PROVINCE_ISOLATED_CAPITAL_MULT", 0.9);
	if(controller && controller < catalog.countries.size() && catalog.countries[controller].overlord == receiver)
		v *= d.get("NAI.PEACE_TERMS_PROVINCE_VASSAL_MULT", 0.75);
	int adjacent = 0;
	if(p < catalog.neighbors.size())
		for(const auto q : catalog.neighbors[p]) if(q < catalog.owners.size() && catalog.owners[q] == receiver) ++adjacent;
	if(adjacent > 0) v *= 1.0 + std::min(adjacent + 1, 4) * d.get("NAI.PEACE_TERMS_PROVINCE_REAL_ADJACENT_MULT", 0.5);
	const double oe_max = d.get("NAI.PEACE_TERMS_PROVINCE_OVEREXTENSION_MAX_MULT", 1.5);
	const double overextension = r.overextension / 100.0;
	double f = std::max(d.get("NAI.PEACE_TERMS_PROVINCE_OVEREXTENSION_MIN_MULT", 0.75), oe_max - overextension * oe_max);
	if(overextension >= d.get("NDiplomacy.OVEREXTENSION_THRESHOLD", 1.0)) f = 0.0;
	if(war.goal_province && profile.original_id == war.goal_province) {
		f = std::max(f, 1.0);
		v *= d.get("NAI.PEACE_TERMS_PROVINCE_WARGOAL_MULT", 2.0);
	}
	if(core) v *= d.get("NAI.PEACE_TERMS_PROVINCE_CORE_MULT", 3.0);
	else {
		if(claim) v *= d.get("NAI.PEACE_TERMS_PROVINCE_CLAIM_MULT", 2.0);
		v *= f;
	}
	if(adjacent == 0) v *= !core && !claim && !interest ? d.get("NAI.PEACE_TERMS_PROVINCE_NO_INTEREST_MULT", 0.0) : d.get("NAI.PEACE_TERMS_PROVINCE_NOT_ADJACENT_MULT", 0.5);
	if(attacking && std::ranges::binary_search(war.goal_provinces, p)) v *= d.get("NAI.PEACE_TERMS_CB_MULT", 2.0);
	return v;
}
// Country +0x96c8 (FUN_14093ca70 without the flag): military tactics without discipline x (max manpower in thousands
// + 2 x the land force limit), at least 1, in 17.15.
inline int64_t preview_ai_manpower_strength(preview_country const& k) {
	const double tactics = k.military.military_tactics / std::max(1e-9, k.military.discipline);
	return std::llround(std::max(1.0, tactics * (k.economy.max_manpower / 1000.0 + 2.0 * k.economy.land_force_limit)) * 32768.0);
}
// Country::GetRelativeStrength (FUN_1403ae8f0) of a over b without allies, in thousandths: the mean of the manpower
// strength ratio (+0x96c8, each side + 1.0) and the autonomy-adjusted development ratio (+0xe28 + 1000 each side), as
// preview_ai_relative_strength (eu4_preview_ai_rivals.hpp) computes it from its context.
inline int preview_ai_relative_strength_now(preview_catalog const& catalog, unsigned a, unsigned b) {
	int64_t da = 1000, db = 1000;
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.province_profiles.size(); ++p) {
		const unsigned o = catalog.owners[p];
		if(o != a && o != b) continue;
		auto const& profile = catalog.province_profiles[p];
		const int64_t dev = int64_t(profile.development[0] + profile.development[1] + profile.development[2]) * 1000;
		const int64_t autonomy = int64_t(std::llround(std::clamp(profile.local_autonomy, 0.0, 100.0) * 1000.0));
		(o == a ? da : db) += (1000 - autonomy * 1000 / 100000) * dev / 1000;
	}
	const int64_t sa = 0x8000 + preview_ai_manpower_strength(catalog.countries[a]), sb = 0x8000 + preview_ai_manpower_strength(catalog.countries[b]);
	const float f = float((sa << 15) / sb) * 3.0517578e-5f;
	float fx = f * 1000.0f + 0.5f;
	if(f < 0.0f) fx = std::floor(fx);
	return int((int64_t(fx) + da * 1000 / db) * 1000 / 2000);
}
// The subjects counted against the AI's vassal limit: those whose type has the +0x14a flag, read as can_be_annexed
// (vassals, marches, daimyo vassals; not tributaries, unions or colonies; inferred).
inline int preview_ai_annexable_subjects(preview_catalog const& catalog, unsigned c) {
	int n = 0;
	for(unsigned s = 1; s < catalog.countries.size(); ++s) {
		auto const& k = catalog.countries[s];
		if(k.overlord != c || !k.owned) continue;
		const auto t = catalog.subject_annex.find(k.subject_type);
		if(t != catalog.subject_annex.end() && t->second.first) ++n;
	}
	return n;
}
// The vassalize item's value (FUN_1409afa30, ENFORCED_VASSALAGE) for receiver r on t, in points:
// PEACE_TERMS_VASSAL_BASE_MULT x PEACE_TERMS_BASE_SCORE, else 0 when t is stronger than 330 thousandths of r (660 when
// r's government is nomad; the religion-flag exception is a DLC case left out), both are nomad, r has more than 2
// subjects counted (preview_ai_annexable_subjects; 6 in a religion-flag case left out), t's opinion of r is below -100,
// or vassalization is neither the war goal's option nor wanted by r's domineering attitude (ai_domineering).
inline double preview_ai_vassal_term_value(preview_catalog const& catalog, preview_catalog::war const& war, unsigned r, unsigned t, bool attacking) {
	if(!r || !t || r >= catalog.countries.size() || t >= catalog.countries.size() || r == t) return 0.0;
	auto const& cr = catalog.countries[r];
	auto const& ct = catalog.countries[t];
	if(!ct.owned || ct.overlord || cr.overlord) return 0.0;
	if(preview_ai_relative_strength_now(catalog, t, r) > (cr.gov_nomad ? 660 : 330)) return 0.0;
	if(cr.gov_nomad && ct.gov_nomad) return 0.0;
	if(preview_ai_annexable_subjects(catalog, r) > 2) return 0.0;
	if(const auto range = preview_opinion_range(catalog, t, r); range && (range->first + range->second) / 2.0 < -100.0) return 0.0;
	if(!preview_vassal_is_war_goal(catalog, war, attacking) && std::ranges::find(cr.ai_domineering, t) == cr.ai_domineering.end()) return 0.0;
	return catalog.defines.get("NAI.PEACE_TERMS_VASSAL_BASE_MULT", 500.0) * catalog.defines.get("NAI.PEACE_TERMS_BASE_SCORE", 10.0);
}
// The AI's peace demands (eu4.exe FUN_14098c0e0 repeating FUN_14098b670): each round adds, of the items whose war score
// cost still fits in the cap (the war score, at most MAX_WARSCORE), the one the deal values most (FUN_140979a40), until
// none is left with a value above 0. The items are the provinces of every country on the losing side that the winning
// side occupies, taken by the winning leader (a country that loses all its provinces is annexed), and making each
// independent country of the losing side the leader's vassal (preview_ai_vassal_term_value, cost
// preview_peace_vassal_cost); a country's vassalization and its provinces exclude each other (inferred); and gold from the
// losing leader (below). The deal's other options (concede defeat, humiliate, release, return cores to allies) are not
// built yet: their candidate list (the deal's +0x88 items) and validity (vtable +0x80) are not traced.
// Which provinces may be demanded (FUN_14097c300): those the winning side occupies, and every province of the losing
// war leader (FUN_140d94380) whatever its controller, unless a country outside the war holds it
// (PEACE_PROVINCE_OCCUPIED_IN_OTHER_WAR); a secondary participant's only when occupied (PEACE_NEED_TO_CONTROL_PROVINCE).
// No extra cost for an unoccupied province: PEACE_COST_DEMAND_NON_OCCUPIED_PROVINCE_MULT is read only by the define
// loader FUN_14048c940 (no other reference in eu4.exe).
inline preview_peace_terms preview_ai_peace_terms(preview_catalog const& catalog, preview_catalog::war const& war, bool attacking, double cap) {
	preview_peace_terms terms;
	auto const& ours = attacking ? war.attackers : war.defenders;
	auto const& theirs = attacking ? war.defenders : war.attackers;
	if(ours.empty() || theirs.empty()) return terms;
	const unsigned receiver = ours.front();
	cap = std::min(cap, catalog.defines.get("NDiplomacy.MAX_WARSCORE", 100.0));
	double load = preview_governing_used(catalog, receiver);
	struct item { double value, cost; uint16_t p; unsigned vassal = 0; };
	std::vector<item> items;
	for(const auto t : theirs)
		if(const double v = preview_ai_vassal_term_value(catalog, war, receiver, t, attacking); v > 0)
			items.push_back({v, preview_peace_vassal_cost(catalog, war, t, attacking), 0, t});
	for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p) {
		if(std::ranges::find(theirs, catalog.owners[p]) == theirs.end()) continue;
		const bool occupied = std::ranges::find(ours, catalog.controllers[p]) != ours.end();
		const bool leaders = catalog.owners[p] == theirs.front() && std::ranges::find(theirs, catalog.controllers[p]) != theirs.end();
		if(occupied || leaders) items.push_back({0.0, preview_peace_province_cost(catalog, uint16_t(p), war), uint16_t(p)});
	}
	std::vector<unsigned> vassalized, losing; // a vassalized country's provinces and a losing country's vassalization are excluded
	const auto development = [&](uint16_t p) { auto const& dv = catalog.province_profiles[p].development; return double(dv[0] + dv[1] + dv[2]); };
	std::vector<bool> taken(items.size(), false);
	// Gold (the deal's item of type 0, FUN_14098b670): from the losing leader, at most PEACE_COST_GOLD_MAX loans (its loan
	// in whole ducats, at least 1); each round that picks it raises it by that maximum / (PEACE_COST_GOLD_MAX x
	// PEACE_COST_GOLD_STEP), one point of war score, in thousandths. Its value (FUN_1409b4500) is PEACE_TERMS_BASE_SCORE x
	// PEACE_TERMS_GOLD_BASE_MULT, x PEACE_TERMS_CB_MULT when the war goal lists po_gold (FUN_140979a40); gold is exempt
	// from PEACE_TERMS_MIN_SCORE (types 0, 7 and 11). Taken after the other items when values tie.
	auto const& defs = catalog.defines;
	const unsigned giver = theirs.front();
	const double gold_max_loans = defs.get("NDiplomacy.PEACE_COST_GOLD_MAX", 5.0), gold_step_cost = defs.get("NDiplomacy.PEACE_COST_GOLD_STEP", 5.0);
	const double max_gold = std::max(1.0, std::floor(preview_loan_size(catalog, giver)) * gold_max_loans);
	const double gold_step = gold_max_loans * gold_step_cost > 0 ? std::floor(max_gold * 1000.0 / (gold_max_loans * gold_step_cost)) / 1000.0 : 0.0;
	const double gold_value = defs.get("NAI.PEACE_TERMS_BASE_SCORE", 10.0) * defs.get("NAI.PEACE_TERMS_GOLD_BASE_MULT", 0.1) *
		(preview_gold_is_war_goal(catalog, war, attacking) ? defs.get("NAI.PEACE_TERMS_CB_MULT", 2.0) : 1.0);
	for(;;) {
		int best = -1;
		double best_value = 0;
		for(size_t k = 0; k < items.size(); ++k) {
			if(taken[k] || terms.cost + items[k].cost > cap) continue;
			const unsigned whose = items[k].vassal ? items[k].vassal : catalog.owners[items[k].p];
			if(std::ranges::find(vassalized, whose) != vassalized.end() || (items[k].vassal && std::ranges::find(losing, whose) != losing.end())) continue;
			const double v = items[k].vassal ? items[k].value : preview_ai_province_term_value(catalog, war, receiver, items[k].p, load + development(items[k].p), attacking);
			if(v > best_value) { best_value = v; best = int(k); }
		}
		if(gold_step > 0 && gold_value > best_value) {
			const double next = std::min(terms.gold + gold_step, max_gold);
			const double added = preview_peace_gold_amount_cost(catalog, war, giver, next, attacking) - preview_peace_gold_amount_cost(catalog, war, giver, terms.gold, attacking);
			if(next > terms.gold && terms.cost + added <= cap) {
				terms.cost += added;
				if(!preview_gold_is_war_goal(catalog, war, attacking)) terms.non_goal_cost += added;
				terms.gold = next;
				continue;
			}
		}
		if(best < 0) break;
		taken[size_t(best)] = true;
		auto const& it = items[size_t(best)];
		terms.cost += it.cost;
		if(it.vassal) {
			terms.vassals.push_back(it.vassal);
			vassalized.push_back(it.vassal);
			if(!preview_vassal_is_war_goal(catalog, war, attacking)) terms.non_goal_cost += it.cost;
			continue;
		}
		if(std::ranges::find(losing, catalog.owners[it.p]) == losing.end()) losing.push_back(catalog.owners[it.p]);
		terms.provinces.push_back(it.p);
		load += development(it.p);
		if(!war.goal_province || catalog.province_profiles[it.p].original_id != war.goal_province) terms.non_goal_cost += it.cost;
	}
	return terms;
}
// Whether an AI country refuses to give up its province p for lack of occupied forts (DIPLO_WAR_UNOCCUPIED_FORTS,
// FUN_1409829d0 -> FUN_14036eb10, the search FUN_14042c9c0 with the classifier FUN_14036e950): from p, over land
// neighbours the country owns, sum the fort levels of the provinces its enemies in the war control and of those its own
// side controls; it refuses when the first is 0 and the second above 0 (forts there, none taken).
inline bool preview_unoccupied_forts(preview_catalog const& catalog, preview_catalog::war const& war, unsigned owner, uint16_t p) {
	if(p >= catalog.owners.size() || catalog.owners[p] != owner) return false;
	const bool attacking = std::ranges::find(war.attackers, owner) != war.attackers.end();
	auto const& own_side = attacking ? war.attackers : war.defenders;
	auto const& enemies = attacking ? war.defenders : war.attackers;
	std::vector<uint16_t> queue{p};
	std::vector<bool> seen(catalog.owners.size(), false);
	seen[p] = true;
	int taken = 0, held = 0;
	for(size_t i = 0; i < queue.size(); ++i) {
		const uint16_t q = queue[i];
		if(q < catalog.province_profiles.size() && q < catalog.controllers.size()) {
			const int level = int(std::lround(catalog.province_profiles[q].fort_level));
			if(level > 0) {
				if(std::ranges::find(enemies, catalog.controllers[q]) != enemies.end()) taken += level;
				else if(std::ranges::find(own_side, catalog.controllers[q]) != own_side.end()) held += level;
			}
		}
		if(q < catalog.neighbors.size())
			for(const auto n : catalog.neighbors[q])
				if(n < catalog.owners.size() && !seen[n] && catalog.owners[n] == owner) { seen[n] = true; queue.push_back(n); }
	}
	return taken == 0 && held > 0;
}
// An AI country's acceptance of a deal in which it gives provinces and gold (FUN_1401bf150, the giving side's branch; see
// preview_ai_peace_day): min(its enthusiasm + the war score of the side it gives to, 101) less the deal's cost rounded up,
// and DIPLO_WAR_UNOCCUPIED_FORTS (-1000) when a province it would give lies behind forts none of which is taken. It accepts
// above 0. With nothing to give the deal is a white peace, accepted when the enthusiasm exceeds the AI's own lead (the
// receiving side's branch, nothing less min(lead - enthusiasm, 101), gives the same).
struct preview_ai_deal_acceptance {
	int value = 0, enthusiasm = 0, score = 0, cost = 0;
	bool unoccupied_forts = false;
};
inline preview_ai_deal_acceptance preview_ai_deal_acceptance_of(preview_catalog const& catalog, preview_catalog::war const& war,
		unsigned giver, double taker_score, double cost, std::vector<uint16_t> const& provinces) {
	preview_ai_deal_acceptance r;
	r.enthusiasm = preview_ai_war_enthusiasm(catalog, war, giver);
	r.score = int(std::lround(taker_score));
	r.cost = int(std::ceil(cost));
	r.unoccupied_forts = std::ranges::any_of(provinces, [&](uint16_t p) { return preview_unoccupied_forts(catalog, war, giver, p); });
	r.value = std::min(r.enthusiasm + r.score, 101) - r.cost -
		(r.unoccupied_forts ? 1000 : 0); // the exe's own -1000 for DIPLO_WAR_UNOCCUPIED_FORTS, not a define
	return r;
}
// The war score the winning AI leader asks for (FUN_140132c40 from FUN_1401bf150; see preview_ai_peace_day): war score
// - its enthusiasm + 1, 0 below PEACE_INCONCLUSIVE_THRESHOLD, at most 100.
inline int preview_ai_peace_cap(preview_catalog const& catalog, preview_catalog::war const& war, unsigned winner, int war_score) {
	int cap = std::min(std::abs(war_score) - preview_ai_war_enthusiasm(catalog, war, winner), 101) + 1;
	if(cap < catalog.defines.get_int("NAI.PEACE_INCONCLUSIVE_THRESHOLD", 10)) cap = 0;
	return std::min(cap, 100);
}
// The AI's peace (eu4.exe FUN_140132c40, run for each war of an AI war leader; acceptance FUN_1401bf150). Each day, for a
// war whose war score is not at 100 either way, a war leader acts with a draw % 14 <= 3 (the exe's day hash). Then:
// - the leader ahead by at least PEACE_INCONCLUSIVE_THRESHOLD (10) demands what it would itself accept: FUN_140132c40
//   sizes the deal by 1 - its own acceptance of an empty deal, and that acceptance (FUN_1401bf150 for the receiving
//   side, deal flag +0x20 clear) is the deal's cost less min(war score - enthusiasm, 101). So the cap is
//   war score - the winner's enthusiasm + 1, 0 below PEACE_INCONCLUSIVE_THRESHOLD, at most 100: a winner still keen on
//   the war (enthusiasm below 0) asks for more than its war score. The deal (preview_ai_peace_terms: provinces of the
//   losing side, valued by the PEACE_TERMS defines) is built to that cap, so the winner accepts it by
//   DIPLO_BEST_POSSIBLE_PEACE_OFFER (nothing more fits). The other leader accepts when min(war score + its enthusiasm,
//   101) less the deal's cost is above 0 (DIPLO_WAR_SCORE, DIPLO_PEACEOFFER_VALUE, the enthusiasm; the giving side's
//   branch);
// - below the threshold, a white peace when both leaders' enthusiasm is above 0.
// Gold (the deal's gold item) passes from the losing leader's treasury to the winner's.
// Not ported: the acceptance's other lines (unconditional surrender, the war goal besieged, high demands, personalities,
// annexation, other peace options: concede defeat, humiliate, release, return cores), separate peace for allies, and AI offers to the
// human player (the player's own offers are judged by preview_ai_deal_acceptance_of).
// Returns the provinces whose owner or controller changed; truce_until gives a truce's end from its months.
template<typename F>
inline std::vector<uint16_t> preview_ai_peace_day(preview_catalog& catalog, unsigned player, std::mt19937& dice, F&& truce_until) {
	std::vector<uint16_t> changed;
	std::optional<preview_war_cache_scope> cache_holder;
	{ const preview_clock_profile _p("ai_peace_day: cache"); cache_holder.emplace(catalog); }
	auto& cache = *cache_holder; // rebuilt after each peace, which moves provinces
	// MERCATOR_AI_PEACE_DEBUG: each war once a year (leaders, age in days, war score, both enthusiasms) and each peace.
	static const bool debug = std::getenv("MERCATOR_AI_PEACE_DEBUG") != nullptr;
	if(debug && catalog.today % 365 == 0)
		for(auto const& w : catalog.wars)
			if(!w.attackers.empty() && !w.defenders.empty())
				std::fprintf(stderr, "ai war %s %s age %d score %.1f enthusiasm %d %d\n", catalog.countries[w.attackers.front()].tag.c_str(),
					catalog.countries[w.defenders.front()].tag.c_str(), int(catalog.today - std::min(catalog.today, w.start)), preview_war_score(catalog, w, true),
					preview_ai_war_enthusiasm(catalog, w, w.attackers.front()), preview_ai_war_enthusiasm(catalog, w, w.defenders.front()));
	for(size_t i = 0; i < catalog.wars.size();) {
		auto const& war = catalog.wars[i];
		if(war.attackers.empty() || war.defenders.empty()) { ++i; continue; }
		const unsigned a = war.attackers.front(), d = war.defenders.front();
		if(preview_human(catalog, a, player) || preview_human(catalog, d, player) || a == catalog.rolled_player || d == catalog.rolled_player) { ++i; continue; }
		double score;
		{ const preview_clock_profile _p("ai_peace_day: score"); score = preview_war_score(catalog, war, true); }
		if(std::abs(score) < 100.0 && dice() % 14 > 3) { ++i; continue; }
		const preview_clock_profile _p("ai_peace_day: offer");
		const int ws = int(std::lround(score));
		bool done = false;
		double taken = 0;
		// For the war log: the losing side's provinces the winning side holds, the deal's cost, the cap and both enthusiasms.
		int log_occupied = 0, log_cap = 0, log_enth_w = 0, log_enth_l = 0;
		double log_cost = 0, log_gold = 0;
		if(preview_war_log() && ws != 0) {
			auto const& win_side = ws > 0 ? war.attackers : war.defenders;
			auto const& lose_side = ws > 0 ? war.defenders : war.attackers;
			for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p)
				if(std::ranges::find(lose_side, catalog.owners[p]) != lose_side.end() && std::ranges::find(win_side, catalog.controllers[p]) != win_side.end()) ++log_occupied;
			log_enth_w = preview_ai_war_enthusiasm(catalog, war, ws > 0 ? a : d);
			log_enth_l = preview_ai_war_enthusiasm(catalog, war, ws > 0 ? d : a);
		}
		const auto owned_by = [&](unsigned who) { return int(std::ranges::count(catalog.owners, who)); };
		const int a_before = owned_by(a), d_before = owned_by(d);
		const int age = int(catalog.today - std::min(catalog.today, war.start));
		if(std::abs(ws) >= catalog.defines.get_int("NAI.PEACE_INCONCLUSIVE_THRESHOLD", 10)) {
			const bool attacking = ws > 0;
			const unsigned loser = attacking ? d : a, winner = attacking ? a : d;
			const int cap = preview_ai_peace_cap(catalog, war, winner, ws);
			auto terms = cap > 0 ? preview_ai_peace_terms(catalog, war, attacking, double(cap)) : preview_peace_terms{};
			// An AI loser refuses provinces behind forts none of which is taken (DIPLO_WAR_UNOCCUPIED_FORTS, -1000). Once
			// the war is more than 5 years old (FUN_140132c40: start + 0xab18 hours, a constant in the code, before today)
			// the winner drops them from the deal (FUN_1409829d0 lists them) and the loser judges what is left.
			int refused = 0;
			if(!preview_human(catalog, loser, player) && loser != catalog.rolled_player && !terms.provinces.empty()) {
				const bool prune = age > 5 * 365;
				std::vector<uint16_t> kept;
				for(const auto p : terms.provinces) {
					if(!preview_unoccupied_forts(catalog, war, loser, p)) { kept.push_back(p); continue; }
					if(!prune) { refused = 1000; break; }
					const double c = preview_peace_province_cost(catalog, p, war);
					terms.cost -= c;
					if(!war.goal_province || catalog.province_profiles[p].original_id != war.goal_province) terms.non_goal_cost -= c;
				}
				if(prune) terms.provinces = std::move(kept);
			}
			log_cap = cap;
			log_cost = terms.cost;
			// MERCATOR_AI_PEACE_DEBUG: a deal left empty although the winner occupies land, with each candidate's inputs.
			if(debug && cap > 0 && terms.provinces.empty() && terms.vassals.empty()) {
				auto const& win_side = attacking ? war.attackers : war.defenders;
				auto const& lose_side = attacking ? war.defenders : war.attackers;
				auto const& r = catalog.countries[winner];
				std::fprintf(stderr, "ai empty deal %s %s score %d cap %d governing %.0f/%.0f overextension %.1f wanted %zu scored %zu\n", r.tag.c_str(), catalog.countries[loser].tag.c_str(),
					ws, cap, preview_governing_used(catalog, winner), preview_governing_capacity(r), r.overextension, r.ai_wanted.size(), r.ai_scored.size());
				for(size_t p = 1; p < catalog.owners.size() && p < catalog.controllers.size(); ++p) {
					if(std::ranges::find(lose_side, catalog.owners[p]) == lose_side.end() || std::ranges::find(win_side, catalog.controllers[p]) == win_side.end()) continue;
					auto const& prof = catalog.province_profiles[p];
					int adjacent = 0;
					if(p < catalog.neighbors.size()) for(const auto q : catalog.neighbors[p]) if(q < catalog.owners.size() && catalog.owners[q] == winner) ++adjacent;
					std::fprintf(stderr, "  candidate %u owner %s core %d claim %d adjacent %d cost %.1f value %.1f\n", unsigned(prof.original_id), catalog.countries[catalog.owners[p]].tag.c_str(),
						int(std::ranges::find(prof.core_countries, winner) != prof.core_countries.end()), int(std::ranges::find(prof.claim_countries, winner) != prof.claim_countries.end()),
						adjacent, preview_peace_province_cost(catalog, uint16_t(p), war),
						preview_ai_province_term_value(catalog, war, winner, uint16_t(p), preview_governing_used(catalog, winner), attacking));
				}
			}
			static const bool vassal_debug = std::getenv("MERCATOR_AI_VASSAL_DEBUG") != nullptr;
			if(vassal_debug) {
				const unsigned receiver = attacking ? a : d;
				for(const auto t : attacking ? war.defenders : war.attackers)
					if(std::ranges::find(catalog.countries[receiver].ai_domineering, t) != catalog.countries[receiver].ai_domineering.end())
						std::fprintf(stderr, "ai vassal peace %s %s score %d value %.0f cost %.1f strength %d taken %zu vassals %zu\n", catalog.countries[receiver].tag.c_str(),
							catalog.countries[t].tag.c_str(), ws, preview_ai_vassal_term_value(catalog, war, receiver, t, attacking),
							preview_peace_vassal_cost(catalog, war, t, attacking), preview_ai_relative_strength_now(catalog, t, receiver), terms.provinces.size(), terms.vassals.size());
			}
			// After the pruning above, any fort still refused is in the deal; the acceptance counts it (preview_ai_deal_acceptance_of).
			const int acceptance = refused ? -1 : preview_ai_deal_acceptance_of(catalog, war, loser, std::abs(ws), terms.cost, terms.provinces).value;
			if(cap > 0 && acceptance > 0) {
				// Gold passes from the losing leader's treasury to the winner's (the treasury may go below 0).
				if(terms.gold > 0) {
					catalog.countries[loser].military.treasury -= terms.gold;
					catalog.countries[winner].military.treasury += terms.gold;
					log_gold = terms.gold;
				}
				const double gold_cost = preview_peace_gold_amount_cost(catalog, war, loser, terms.gold, attacking); // before the war is ended
				const auto out = preview_enforce_peace(catalog, i, attacking, &taken, &terms.provinces, double(cap), &terms.vassals);
				taken += gold_cost;
				changed.insert(changed.end(), out.begin(), out.end());
				done = true;
			}
		} else if(preview_ai_war_enthusiasm(catalog, war, a) > 0 && preview_ai_war_enthusiasm(catalog, war, d) > 0) {
			const std::vector<uint16_t> none;
			const auto out = preview_enforce_peace(catalog, i, true, &taken, &none, 0.0);
			changed.insert(changed.end(), out.begin(), out.end());
			done = true;
		}
		if(done) {
			if(debug) std::fprintf(stderr, "ai peace %s %s score %d taken %.1f\n", catalog.countries[a].tag.c_str(), catalog.countries[d].tag.c_str(), ws, taken);
			if(std::FILE* log = preview_war_log()) {
				const int a_after = owned_by(a), d_after = owned_by(d);
				const int moved = std::abs(a_after - a_before);
				std::fprintf(log, "peace %d %d %s %s %d %d %d %s occupied %d cap %d cost %.1f enthusiasm %d %d gold %.0f\n", int((catalog.start_days + catalog.today) / 365), age,
					catalog.countries[a].tag.c_str(), catalog.countries[d].tag.c_str(), ws, moved, ws > 0 ? d_after : a_after, moved ? "provinces" : log_gold > 0 ? "gold" : "white",
					log_occupied, log_cap, log_cost, log_enth_w, log_enth_l, log_gold);
			}
			catalog.truces.push_back({a, d, truce_until(preview_truce_months(catalog, taken))});
			cache.rebuild(catalog);
			continue;
		}
		++i;
	}
	return changed;
}
} // namespace
} // namespace extension
