#pragma once
// Disasters (common/disasters, eu4.exe disaster.cpp and country.cpp).
//
// - Monthly, per country with a city (FUN_1403e0c30): each running disaster that has not met its can_end fires its
//   on_monthly block (FUN_140943d00, as an on_action: its `events` whose trigger holds, one of its weighted
//   `random_events`). Then for each other disaster:
//   - potential failing: progress 0, not moving;
//   - not moving: can_stop holding, or can_start failing, gives the same; otherwise it starts moving (below);
//   - moving and can_stop failing: progress += the progress block (each `modifier = { factor }` whose triggers hold,
//     added; FUN_14047c240), clamped to 0..100; below 100 with a rise, the country's variable <key>_progress is set
//     and on_progress_effect runs; at 100 the disaster starts (FUN_1403e0ab0);
//   - moving and can_stop holding: with a down_progress block, progress -= its factor + its holding modifiers' factors
//     and stops moving at 0; without one (+0x520, set by default in the constructor FUN_14047a620), progress 0.
//   Progress is kept in thousandths, as eu4.exe does (100000 = 100; DISASTER_ESTIMATED_START divides by it).
// - Start (FUN_1403e0ab0): its on_start event fires (FUN_1406f4f40), on_start_effect runs, it joins the running list
//   (+0xc98) and its progress is set to 0. Its `modifier` applies while it runs.
// - End: Mercator ends a running disaster in the month its can_end holds, firing its on_end event. The place eu4.exe
//   does this is not traced (FUN_1403e0c30 only skips on_monthly then), so this is approximate. end_disaster ends one
//   without the event.
// Not here: ended_by_country_breaking_to_rebels, stability_hit_on_war (STABHIT_ON_DECLARE_WAR_DISASTER) and the
// player's start notification (FUN_1401f2020 0xf).
#include "world_preview_catalog.hpp"
#include "eu4_preview_definitions.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string_view>

namespace extension {

// A progress block: (factor in thousandths, modifier block) per `modifier`, and its own `factor` (down_progress).
inline int preview_read_disaster_progress(mercator::eu4::script::Document const& doc, uint32_t block, std::vector<std::pair<int, uint32_t>>& out) {
	int base = 0;
	for(auto f = doc.nodes[block].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(!n.block && n.key == "factor") base = int(std::lround(std::atof(n.value.c_str()) * 1000.0));
		else if(n.block && n.key == "modifier") {
			int factor = 1000;
			for(auto m = n.first_child; m; m = doc.nodes[m].next_sibling)
				if(!doc.nodes[m].block && doc.nodes[m].key == "factor") factor = int(std::lround(std::atof(doc.nodes[m].value.c_str()) * 1000.0));
			out.emplace_back(factor, f);
		}
	}
	return base;
}

inline void preview_read_disaster(mercator::eu4::script::Document const& doc, uint32_t d, preview_catalog::disaster_entry& disaster) {
	const auto unquote = [](std::string v) { std::erase(v, '"'); return v; };
	for(auto f = doc.nodes[d].first_child; f; f = doc.nodes[f].next_sibling) {
		auto const& n = doc.nodes[f];
		if(n.block) {
			if(n.key == "potential") disaster.potential = f;
			else if(n.key == "can_start") disaster.can_start = f;
			else if(n.key == "can_stop") disaster.can_stop = f;
			else if(n.key == "can_end") disaster.can_end = f;
			else if(n.key == "on_monthly") disaster.on_monthly = f;
			else if(n.key == "on_start_effect") disaster.on_start_effect = f;
			else if(n.key == "on_progress_effect") disaster.on_progress_effect = f;
			else if(n.key == "progress") preview_read_disaster_progress(doc, f, disaster.progress);
			else if(n.key == "down_progress") { disaster.down_base = preview_read_disaster_progress(doc, f, disaster.down_progress); disaster.reset_on_stop = false; }
			else if(n.key == "modifier") disaster.modifiers = preview_modifiers_of(doc, f);
		} else {
			if(n.key == "on_start") disaster.on_start = unquote(n.value);
			else if(n.key == "on_end") disaster.on_end = unquote(n.value);
			else if(n.key == "ended_by_country_breaking_to_rebels") disaster.ended_by_rebels = n.value != "no";
			else if(n.key == "stability_hit_on_war") disaster.stability_hit_on_war = n.value != "no";
		}
	}
}

inline int preview_disaster_index(preview_catalog const& catalog, std::string_view key) {
	for(size_t k = 0; k < catalog.disasters.size(); ++k) if(catalog.disasters[k].key == key) return int(k);
	return -1;
}
inline void preview_disaster_slots(preview_catalog const& catalog, preview_country& c) {
	// Each list on its own: a restored record may carry progress without the moving flags (Harbor #447).
	if(c.disaster_progress.size() < catalog.disasters.size()) c.disaster_progress.resize(catalog.disasters.size(), 0);
	if(c.disaster_moving.size() < catalog.disasters.size()) c.disaster_moving.resize(catalog.disasters.size(), 0);
}
inline bool preview_disaster_running(preview_country const& c, int k) {
	return k >= 0 && std::ranges::find(c.active_disasters, uint16_t(k)) != c.active_disasters.end();
}
inline int preview_disaster_progress(preview_country const& c, int k) {
	return k >= 0 && size_t(k) < c.disaster_progress.size() ? c.disaster_progress[size_t(k)] : 0;
}
inline int preview_disaster_year(preview_catalog const& catalog) {
	const int days = catalog.start_days + int(catalog.today);
	return days >= 0 ? days / 365 : -((-days + 364) / 365);
}
// The monthly change (thousandths) of a disaster that is not running: the progress block, or minus down_progress's
// when can_stop holds (FUN_14047c240).
inline int preview_disaster_change(preview_catalog const& catalog, unsigned country, preview_catalog::disaster_entry const& d, bool down) {
	auto const& doc = *catalog.event_documents[d.document];
	const preview_trigger_scope scope{&catalog, country, preview_disaster_year(catalog), 0, country};
	int change = down ? -d.down_base : 0;
	for(auto const& [factor, block] : down ? d.down_progress : d.progress)
		if(preview_eval_trigger(doc, block, scope) == true) change += down ? -factor : factor;
	return change;
}
inline bool preview_disaster_holds(preview_catalog const& catalog, unsigned country, preview_catalog::disaster_entry const& d, uint32_t block) {
	if(!block) return true;
	return preview_eval_trigger(*catalog.event_documents[d.document], block, {&catalog, country, preview_disaster_year(catalog), 0, country}) == true;
}
// Whether a block's triggers all hold, with "no block" counting as not holding (can_stop / can_end missing).
inline bool preview_disaster_block_true(preview_catalog const& catalog, unsigned country, preview_catalog::disaster_entry const& d, uint32_t block) {
	return block && preview_disaster_holds(catalog, country, d, block);
}

inline bool preview_disaster_trace() { static const bool on = std::getenv("MERCATOR_TRACE_DISASTERS") != nullptr; return on; }
inline void preview_start_disaster(preview_catalog& catalog, unsigned country, int k, std::mt19937* dice) {
	auto& c = catalog.countries[country];
	if(preview_disaster_running(c, k)) return;
	if(preview_disaster_trace()) std::fprintf(stderr, "disaster start day=%d %s %s\n", int(catalog.today), c.tag.c_str(), catalog.disasters[size_t(k)].key.c_str());
	auto const& d = catalog.disasters[size_t(k)];
	if(!d.on_start.empty()) preview_queue_event(catalog, country, d.on_start, 0, 0, catalog.today);
	if(d.on_start_effect) {
		const auto keep = catalog.event_documents[d.document];
		preview_effect_context ctx{&catalog, country, catalog.today, preview_disaster_year(catalog), &catalog.pending_events};
		ctx.random = dice;
		preview_run_effects(*keep, d.on_start_effect, ctx);
	}
	c.active_disasters.push_back(uint16_t(k));
	preview_disaster_slots(catalog, c);
	c.disaster_progress[size_t(k)] = 0;
	for(auto const& [key, value] : d.modifiers) c.start_modifiers[key] += value;
}
// Ends a running disaster: its modifier and its add_disaster_modifier modifiers go; with on_end, its event fires.
inline void preview_end_disaster(preview_catalog& catalog, unsigned country, int k, bool on_end) {
	auto& c = catalog.countries[country];
	const auto at = std::ranges::find(c.active_disasters, uint16_t(k));
	if(k < 0 || at == c.active_disasters.end()) return;
	c.active_disasters.erase(at);
	auto const& d = catalog.disasters[size_t(k)];
	if(preview_disaster_trace()) std::fprintf(stderr, "disaster end day=%d %s %s\n", int(catalog.today), c.tag.c_str(), d.key.c_str());
	for(auto const& [key, value] : d.modifiers) c.start_modifiers[key] -= value;
	std::vector<std::string> expiring;
	std::erase_if(c.disaster_modifiers, [&](auto const& m) { if(m.first == k) { expiring.push_back(m.second); return true; } return false; });
	for(auto const& name : expiring) preview_remove_country_modifier(catalog, country, name);
	if(on_end && !d.on_end.empty()) preview_queue_event(catalog, country, d.on_end, 0, 0, catalog.today);
}

// The disasters alert_incoming_disaster lists: (index, monthly change in thousandths).
inline std::vector<std::pair<size_t, int>> preview_looming_disasters(preview_catalog const& catalog, unsigned country) {
	std::vector<std::pair<size_t, int>> out;
	if(!country || country >= catalog.countries.size()) return out;
	auto const& c = catalog.countries[country];
	for(size_t k = 0; k < catalog.disasters.size() && k < c.disaster_moving.size(); ++k) {
		if(!c.disaster_moving[k] || preview_disaster_running(c, int(k))) continue;
		auto const& d = catalog.disasters[k];
		if(!preview_disaster_holds(catalog, country, d, d.potential)) continue;
		if(const int change = preview_disaster_change(catalog, country, d, false); change > 0) out.emplace_back(k, change);
	}
	return out;
}
// MERCATOR_TRACE_DISASTERS: in the first month, per disaster, the countries whose potential holds and those for which
// a block Mercator evaluates comes out undecided (counted as not holding), so gaps in the triggers show.
inline void preview_disaster_audit(preview_catalog const& catalog) {
	for(auto const& d : catalog.disasters) {
		int potential = 0, undecided = 0;
		std::string first;
		for(unsigned id = 1; id < catalog.countries.size(); ++id) {
			if(!catalog.countries[id].owned) continue;
			auto const& doc = *catalog.event_documents[d.document];
			const preview_trigger_scope scope{&catalog, id, preview_disaster_year(catalog), 0, id};
			const auto p = d.potential ? preview_eval_trigger(doc, d.potential, scope) : std::optional<bool>(true);
			if(!p) { ++undecided; if(first.empty()) first = catalog.countries[id].tag + " potential"; continue; }
			if(!*p) continue;
			++potential;
			// MERCATOR_TRACE_DISASTER_TAG=<tag>: each can_start condition's answer for that country.
			if(static const char* who = std::getenv("MERCATOR_TRACE_DISASTER_TAG"); who && catalog.countries[id].tag == who && d.can_start)
				for(auto f = doc.nodes[d.can_start].first_child; f; f = doc.nodes[f].next_sibling) {
					const auto r = preview_eval_trigger_node(doc, f, scope);
					std::fprintf(stderr, "disaster audit %s %s can_start %s = %s\n", d.key.c_str(), who, doc.nodes[f].key.c_str(), !r ? "undecided" : *r ? "yes" : "no");
				}
			for(const auto [name, b] : {std::pair{"can_start", d.can_start}, std::pair{"can_stop", d.can_stop}, std::pair{"can_end", d.can_end}})
				if(b && !preview_eval_trigger(doc, b, scope)) { ++undecided; if(first.empty()) first = catalog.countries[id].tag + " " + name; break; }
		}
		std::fprintf(stderr, "disaster audit %s potential=%d undecided=%d %s\n", d.key.c_str(), potential, undecided, first.c_str());
	}
}
inline void preview_disasters_month(preview_catalog& catalog, std::mt19937* dice) {
	if(catalog.disasters.empty()) return;
	if(static bool audited = false; preview_disaster_trace() && !audited) { audited = true; preview_disaster_audit(catalog); }
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		if(!catalog.countries[id].owned) continue;
		preview_disaster_slots(catalog, catalog.countries[id]);
		// Running disasters: on_monthly until can_end holds; then the end (approximate, see above).
		for(const auto k : std::vector<uint16_t>(catalog.countries[id].active_disasters)) {
			auto const& d = catalog.disasters[k];
			if(preview_disaster_block_true(catalog, id, d, d.can_end)) { preview_end_disaster(catalog, id, k, true); continue; }
			if(d.on_monthly) preview_run_on_action_block(catalog, d.document, d.on_monthly, id, dice);
		}
		for(size_t k = 0; k < catalog.disasters.size(); ++k) {
			auto& c = catalog.countries[id];
			if(preview_disaster_running(c, int(k))) continue;
			auto const& d = catalog.disasters[k];
			auto& progress = c.disaster_progress[k];
			auto& moving = c.disaster_moving[k];
			const auto reset = [&] { progress = 0; moving = 0; };
			if(!preview_disaster_holds(catalog, id, d, d.potential)) { reset(); continue; }
			const bool stop = preview_disaster_block_true(catalog, id, d, d.can_stop);
			if(!moving && (stop || !preview_disaster_holds(catalog, id, d, d.can_start))) { reset(); continue; }
			if(!stop) {
				moving = 1;
				const int change = preview_disaster_change(catalog, id, d, false);
				progress = std::clamp(progress + change, 0, 100000);
				if(progress >= 100000) preview_start_disaster(catalog, id, int(k), dice);
				else if(change > 0) {
					c.variables[d.key + "_progress"] = progress;
					if(d.on_progress_effect) {
						const auto keep = catalog.event_documents[d.document];
						preview_effect_context ctx{&catalog, id, catalog.today, preview_disaster_year(catalog), &catalog.pending_events};
						ctx.random = dice;
						preview_run_effects(*keep, d.on_progress_effect, ctx);
					}
				}
			} else if(d.reset_on_stop) {
				reset();
			} else {
				progress += preview_disaster_change(catalog, id, d, true);
				if(progress < 1) reset();
			}
			if(preview_disaster_trace() && moving && progress > 0)
				std::fprintf(stderr, "disaster progress day=%d %s %s %.3f\n", int(catalog.today), c.tag.c_str(), d.key.c_str(), progress / 1000.0);
		}
	}
}

}
