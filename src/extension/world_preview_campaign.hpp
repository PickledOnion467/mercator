#pragma once
// Campaign capture and replacement: the engine side of native campaign persistence (Harbor #26; Mercator's design, not
// an EU4 rule). The host freezes the authoritative simulation between two days (preview::sim_transaction), copies
// everything a resumed game needs into an owned preview_campaign_capture, and lets the simulation go on; encoding the
// capture (to a native .eu4 through Codex's Mercator.Eu4Save, plus its sidecar) happens off the simulation thread.
// Resuming builds a capture from a save, validates it against the loaded content (preview_campaign_validate), and only
// then swaps it in (preview::replace_campaign), keeping the previous state when anything fails.
//
// What a capture holds:
// - the catalog's transferred members (world_preview_snapshot.hpp): every value the simulation or a player command
//   changes. The kept members (static content, interface caches) are left empty and come from the loaded content;
// - the date, the playing country, the eight dice streams of the day step, the pulse month counter;
// - tick (days simulated since the campaign began, catalog.campaign_tick) and last_sequence (the last committed player
//   command transaction), so a host can pair a revision with its command log.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>
#include <random>
#include <string>

#include "world_preview_catalog.hpp"
#include "world_preview_snapshot.hpp"

namespace extension {

struct preview_campaign_capture {
	static constexpr uint32_t current_format = 1;
	uint32_t format = current_format;
	preview_catalog catalog; // transferred members only
	int32_t date = 0;        // sys::date value (days after the scenario's start date, Alice's one-based civil days)
	unsigned player = 0;     // compact country index, 0 for an observer
	uint64_t tick = 0;       // catalog.campaign_tick at capture
	uint64_t last_sequence = 0;
	unsigned event_months = 0;
	// The day step's dice, in this order: military, event, ai_spend, ai_build, ai_war, ai_rival, ai_alliance, colony.
	std::array<std::mt19937, 8> dice{};
	uint64_t content_key = 0; // preview_campaign_content_key of the content the capture was made with
};

// A fingerprint of the loaded content that a capture depends on: the provinces' original ids, the event ids, the unit
// types and the active DLCs. A capture from other content (another mod set, another game version) is refused.
inline uint64_t preview_campaign_content_key(preview_catalog const& catalog) {
	uint64_t h = 1469598103934665603ull; // FNV-1a
	const auto mix = [&](std::string_view s) {
		for(const unsigned char ch : s) { h ^= ch; h *= 1099511628211ull; }
		h ^= 0xff; h *= 1099511628211ull;
	};
	mix("provinces");
	for(auto const& p : catalog.province_profiles) mix(std::to_string(p.original_id));
	mix("events");
	for(auto const& e : catalog.country_events) mix(e.id);
	mix("units");
	for(auto const& u : catalog.unit_types) mix(u.key);
	mix("dlc");
	for(auto const& d : catalog.active_dlcs) mix(d);
	return h;
}

// Whether a capture can replace the state of `loaded` (the catalog the content was loaded into). Empty when it can,
// otherwise the reason. Checks the format, the content, the shapes the simulation indexes by province and country, the
// player, and that every province's owner and controller is a country.
inline std::string preview_campaign_validate(preview_campaign_capture const& capture, preview_catalog const& loaded) {
	auto const& c = capture.catalog;
	if(capture.format != preview_campaign_capture::current_format) return "unsupported capture format " + std::to_string(capture.format);
	if(capture.content_key != preview_campaign_content_key(loaded)) return "the capture was made with other content";
	if(c.province_profiles.size() != loaded.province_profiles.size()) return "province count differs";
	if(c.owners.size() != loaded.owners.size() || c.controllers.size() != c.owners.size()) return "owner or controller table size differs";
	if(c.countries.size() < 2) return "no countries";
	// Slots are matched by their immutable start_tag (a formed nation's slot carries another tag, change_tag); captures
	// without one (made before start_tag existed) by the current tag. The current tags must then be a permutation the
	// tag index agrees with.
	for(size_t i = 1; i < loaded.countries.size() && i < c.countries.size(); ++i) {
		auto const& want = loaded.countries[i].start_tag.empty() ? loaded.countries[i].tag : loaded.countries[i].start_tag;
		auto const& have = c.countries[i].start_tag.empty() ? c.countries[i].tag : c.countries[i].start_tag;
		if(!want.empty() && have != want)
			return "country " + std::to_string(i) + " is " + have + ", the content has " + want;
	}
	{
		std::unordered_map<std::string, size_t> seen;
		for(size_t i = 1; i < c.countries.size(); ++i) {
			auto const& tag = c.countries[i].tag;
			if(tag.empty()) continue;
			if(!seen.emplace(tag, i).second) return "tag " + tag + " is held by two countries";
			if(!c.tag_index.empty())
				if(const auto f = c.tag_index.find(tag); f == c.tag_index.end() || f->second != i)
					return "the tag index does not map " + tag + " to country " + std::to_string(i);
		}
	}
	if(c.countries.size() < loaded.countries.size()) return "fewer countries than the content defines";
	if(capture.player >= c.countries.size()) return "player index out of range";
	for(size_t p = 0; p < c.owners.size(); ++p)
		if(c.owners[p] >= c.countries.size() || c.controllers[p] >= c.countries.size()) return "province " + std::to_string(p) + " has an unknown owner or controller";
	if(capture.date < 0) return "date before the scenario start";
	if(capture.tick != capture.catalog.campaign_tick) return "tick does not match the state's day count";
	return {};
}

// A digest of the simulation state, for comparing two runs that should agree (the campaign round trip): owners,
// controllers, each owned country's treasury, manpower, power, stability, prestige, tech and allies, the armies'
// owners, places and regiments, wars, the event queues and fired set, and the dice. Not a save format.
inline std::string preview_campaign_digest_text(preview_catalog const& c, std::array<std::mt19937, 8> const& dice) {
	std::string out;
	const auto text = [&](std::string_view s) { out += s; out += ' '; };
	const auto num = [&](double v) { char b[40]; std::snprintf(b, sizeof b, "%.9g", v); text(b); };
	const auto line = [&](std::string_view s) { out += '\n'; out += s; out += ' '; };
	line("owners"); for(auto o : c.owners) num(o);
	line("controllers"); for(auto o : c.controllers) num(o);
	for(auto const& k : c.countries) {
		if(!k.owned) continue;
		line("country"); text(k.tag); num(k.military.treasury); num(k.military.manpower); num(k.stability); num(k.prestige); num(k.corruption);
		for(auto v : k.military.power) num(v);
		for(auto v : k.tech) num(v);
		text("allies"); for(auto a : k.allies) num(a);
		num(double(k.military.loans.size()));
	}
	for(auto const& a : c.armies) {
		// An army with no regiments or ships is a leftover slot (disbanded or merged), which native saves do not record.
		if(a.units.empty()) continue;
		line("army"); num(a.owner); num(a.location); num(double(a.units.size()));
		for(auto const& u : a.units) { num(u.type); num(u.strength); num(u.morale); }
	}
	for(auto const& w : c.wars) { line("war"); for(auto x : w.attackers) num(x); text("|"); for(auto x : w.defenders) num(x); num(w.battle_score); }
	for(auto const& e : c.ai_events) { line("ai_event"); text(e.id); num(e.country); num(double(e.day)); }
	for(auto const& e : c.seat_events) { line("seat_event"); text(e.id); num(e.country); num(double(e.day)); }
	for(auto const& e : c.pending_events) { line("event"); text(e.id); num(double(e.day)); }
	{
		// Sorted: a cold install may record the same events in another order.
		auto fired = c.fired_once;
		std::ranges::sort(fired);
		line("fired"); for(auto const& f : fired) text(f);
	}
	for(size_t k = 0; k < dice.size(); ++k) { line("dice"); num(double(k)); auto copy = dice[k]; num(double(copy())); }
	line("tick"); num(double(c.campaign_tick)); num(double(c.today));
	return out;
}
inline uint64_t preview_campaign_digest(preview_catalog const& c, std::array<std::mt19937, 8> const& dice) {
	uint64_t h = 1469598103934665603ull;
	for(const unsigned char ch : preview_campaign_digest_text(c, dice)) { h ^= ch; h *= 1099511628211ull; }
	return h;
}

// The capture's catalog from an authoritative catalog: its transferred members, copied; the kept members are not copied.
inline void preview_campaign_copy_state(preview_catalog& to, preview_catalog& from) {
	preview_catalog from_kept;
	preview_for_kept_members(from_kept, from, [](auto& a, auto& b) { a = std::move(b); });
	// The kept members go back to from even when the copy throws (a failed allocation), or the live state loses them.
	try { to = from; } catch(...) {
		preview_for_kept_members(from, from_kept, [](auto& a, auto& b) { a = std::move(b); });
		throw;
	}
	preview_for_kept_members(from, from_kept, [](auto& a, auto& b) { a = std::move(b); });
}

} // namespace extension
