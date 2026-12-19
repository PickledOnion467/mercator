#pragma once
// Diplomatic annexation of a subject (eu4.exe's annexation diplomatic action, vtable 141c816d8; docs/EU4_AI_TRACE.md
// "Diplomatic annexation").
//
// Monthly progress (FUN_140a71f30), in whole points:
//  - 0 while the subject is at war with a province of its own held by someone else (NO_ANNEX_PROGRESS_WHILE_PROVINCES_OCCUPIED),
//    or when the overlord has less than 1 diplomatic power (+0x264, NO_ANNEX_PROGRESS_LACK_DIP);
//  - 0 when the subject's liberty desire (FUN_1403ca1a0, held within MIN/MAX_LIBERTY_DESIRE) is at least
//    DIPLOANNEX_LIBERTY_THRESHOLD (50, 14233f8b4);
//  - else 2 + 1 for the same religion (country +0xf30 +0xd8, ANNEX_SAME_RELIGION) + 1 for the same culture group (+0x1228
//    +0x88, ANNEX_SAME_CULTURE) + diplomatic_reputation (modifier 0x85, rounded half away from zero).
// The monthly tick (FUN_140a716d0, vtable +0x70) adds min(progress, what remains) and takes that much diplomatic power
// from the overlord (FUN_14037f500(overlord, 1, -p)).
// Cost (FUN_140a71400): max(0.1, annex_cost_per_development (subject type +0x19c) x (1 + all_power_cost 0x96) x
// (1 - administrative efficiency, FUN_1403fa4b0, at most 0.9) x (1 + diplomatic_annexation_cost 0xc7)) x the subject's
// development (FUN_1403394b0: per province base tax + production + manpower x (1 + local_core_creation 0x100 + a
// province value FUN_140179490), halved when province +0x2e0 is empty, skipping provinces whose core list +0x490 holds
// the overlord: ANNEXTOTALAMOUNT "excluding provinces that are your cores"), truncated to whole points. Left out of the
// development: the x (1 + ...) factor (0 at the start) and the halving (+0x2e0 not identified).
// Validity (FUN_140a72e10): the subject type can_be_annexed (+0x13f), the subject has no other overlord, progress below
// the cost; at the cost the subject's provinces go to the overlord.
// Start: a subject for at least INTEGRATE_VASSAL_MIN_YEARS (10; ANNEXINVALID, FUN_140519430). Then (not traced in
// full) the AI's score FUN_14051b090 weighs its free diplomats (+0x1ffc - +0x754), its monthly
// diplomatic power (FUN_14037f5f0) against the progress, and its wish for the subject's provinces (+0x470); Mercator has
// no diplomats or province wishes, so an AI overlord starts on the subject with the most development among those with
// progress above 0, one at a time (one envoy).
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace extension {
namespace {
inline bool preview_can_annex_type(preview_catalog const& catalog, std::string const& type) {
	const auto found = catalog.subject_annex.find(type);
	return found != catalog.subject_annex.end() && found->second.first;
}
inline int preview_annex_progress(preview_catalog const& catalog, unsigned overlord, unsigned subject) {
	auto const& o = catalog.countries[overlord];
	auto const& s = catalog.countries[subject];
	// The subject at war with one of its provinces held by another.
	for(const size_t p : preview_provinces_of(catalog.owners, subject, catalog.controllers.size()))
		if(catalog.owners[p] == subject && catalog.controllers[p] && catalog.controllers[p] != subject) return 0;
	if(o.military.power[1] < 1.0) return 0;
	const double ld = std::clamp(s.liberty_desire, 0.0, 100.0);
	if(ld >= catalog.defines.get("NDiplomacy.DIPLOANNEX_LIBERTY_THRESHOLD", 50.0)) return 0;
	int p = 2;
	if(!o.religion_key.empty() && o.religion_key == s.religion_key) ++p;
	if(!o.culture_group_key.empty() && o.culture_group_key == s.culture_group_key) ++p;
	const double rep = preview_country_modifier(o, "diplomatic_reputation");
	p += int(rep < 0 ? std::ceil(rep - 0.5) : std::floor(rep + 0.5));
	return std::max(0, p);
}
inline int preview_annex_cost(preview_catalog const& catalog, unsigned overlord, unsigned subject) {
	auto const& o = catalog.countries[overlord];
	auto const& s = catalog.countries[subject];
	const auto type = catalog.subject_annex.find(s.subject_type);
	const double per = type == catalog.subject_annex.end() ? 8.0 : type->second.second;
	const double efficiency = std::min(0.9, preview_country_modifier(o, "administrative_efficiency"));
	const double unit = std::max(0.1, per * (1.0 + preview_country_modifier(o, "all_power_cost")) * (1.0 - efficiency) *
		(1.0 + preview_country_modifier(o, "diplomatic_annexation_cost")));
	double development = 0;
	for(const size_t p : preview_provinces_of(catalog.owners, subject, catalog.province_profiles.size()))
		if(catalog.owners[p] == subject) {
			auto const& profile = catalog.province_profiles[p];
			if(std::ranges::find(profile.core_countries, overlord) != profile.core_countries.end()) continue; // the overlord's cores (+0x490; ANNEXTOTALAMOUNT)
			auto const& d = profile.development;
			development += double(d[0] + d[1] + d[2]);
		}
	return int(std::trunc(unit * development + 1e-9));
}
// The subject's provinces go to the overlord and the subject relation ends.
inline std::vector<uint16_t> preview_complete_annexation(preview_catalog& catalog, unsigned overlord, unsigned subject) {
	std::vector<uint16_t> changed;
	for(const size_t p : preview_provinces_of(catalog.owners, subject))
		if(catalog.owners[p] == subject) {
			catalog.owners[p] = overlord;
			if(p < catalog.controllers.size()) catalog.controllers[p] = overlord;
			changed.push_back(uint16_t(p));
		}
	preview_drop_stale_states(catalog, subject);
	auto& o = catalog.countries[overlord];
	std::erase_if(o.subjects, [&](auto const& x) { return x.first == subject; });
	auto& s = catalog.countries[subject];
	s.overlord = 0;
	s.subject_type.clear();
	if(std::FILE* log = preview_war_log())
		std::fprintf(log, "annex %d %s %s %zu\n", int((catalog.start_days + catalog.today) / 365), o.tag.c_str(), s.tag.c_str(), changed.size());
	return changed;
}
// The month's annexations: progress for those in hand, starts for idle AI overlords. Returns the provinces that changed owner.
inline std::vector<uint16_t> preview_ai_annex_month(preview_catalog& catalog, unsigned player) {
	static const bool debug = std::getenv("MERCATOR_AI_ANNEX_DEBUG") != nullptr;
	std::vector<uint16_t> changed;
	// MERCATOR_AI_ANNEX_DEBUG, once a year: the subjects by what keeps them from annexation.
	if(debug && catalog.today % 365 < 31) {
		int types = 0, young = 0, liberty = 0, no_dip = 0, busy = 0, ready = 0, other = 0;
		std::map<std::string, int> by_type;
		for(unsigned s = 1; s < catalog.countries.size(); ++s) {
			auto const& k = catalog.countries[s];
			if(!k.owned || !k.overlord || k.overlord >= catalog.countries.size()) continue;
			auto const& ov = catalog.countries[k.overlord];
			++by_type[k.subject_type];
			if(!preview_can_annex_type(catalog, k.subject_type)) { ++types; continue; }
			if(catalog.start_days + int(catalog.today) - k.subject_since < catalog.defines.get_int("NDiplomacy.INTEGRATE_VASSAL_MIN_YEARS", 10) * 365) { ++young; continue; }
			if(std::clamp(k.liberty_desire, 0.0, 100.0) >= catalog.defines.get("NDiplomacy.DIPLOANNEX_LIBERTY_THRESHOLD", 50.0)) { ++liberty; continue; }
			if(ov.military.power[1] < 1.0) { ++no_dip; continue; }
			if(ov.annexing == s) { ++ready; continue; }
			if(ov.annexing) { ++busy; continue; }
			++other;
		}
		std::fprintf(stderr, "ai annex subjects day %d not-annexable %d under-10-years %d liberty %d no-dip %d overlord-busy %d annexing %d other %d types", int(catalog.today), types, young, liberty, no_dip, busy, ready, other);
		for(auto const& [t, v] : by_type) std::fprintf(stderr, " %s:%d", t.c_str(), v);
		std::fprintf(stderr, "\n");
	}
	for(unsigned o = 1; o < catalog.countries.size(); ++o) {
		auto& c = catalog.countries[o];
		if(preview_human(catalog, o, player) || o == catalog.rolled_player || !c.owned) { c.annexing = 0; c.annex_started = 0; continue; }
		if(c.annexing) {
			const unsigned s = c.annexing;
			auto const& k = catalog.countries[s];
			const int cost = preview_annex_cost(catalog, o, s) * 1000;
			if(s >= catalog.countries.size() || k.overlord != o || !preview_can_annex_type(catalog, k.subject_type) || c.annex_progress < 0) {
				c.annexing = 0; c.annex_progress = 0; c.annex_started = 0; continue;
			}
			const int p = preview_annex_progress(catalog, o, s);
			if(p * 1000 > 100 && c.annex_progress < cost) {
				const int step = std::min(p, cost / 1000);
				c.military.power[1] -= step;
				c.annex_progress += step * 1000;
			}
			c.annex_progress = std::clamp(c.annex_progress, 0, cost);
			if(c.annex_progress >= cost) {
				const auto out = preview_complete_annexation(catalog, o, s);
				changed.insert(changed.end(), out.begin(), out.end());
				if(debug) std::fprintf(stderr, "ai annex %s %s done cost %d\n", c.tag.c_str(), catalog.countries[s].tag.c_str(), cost / 1000);
				c.annexing = 0; c.annex_progress = 0; c.annex_started = 0;
			}
			continue;
		}
		unsigned best = 0;
		double best_dev = -1;
		for(auto const& [s, name] : c.subjects) {
			if(s >= catalog.countries.size() || catalog.countries[s].overlord != o || !catalog.countries[s].owned) continue;
			if(!preview_can_annex_type(catalog, catalog.countries[s].subject_type)) continue;
			// A subject for at least INTEGRATE_VASSAL_MIN_YEARS (10, 14233f96c; ANNEXINVALID in FUN_140519430).
			if(catalog.start_days + int(catalog.today) - catalog.countries[s].subject_since < catalog.defines.get_int("NDiplomacy.INTEGRATE_VASSAL_MIN_YEARS", 10) * 365) continue;
			if(preview_annex_progress(catalog, o, s) <= 0) continue;
			double dev = 0;
			for(const size_t p : preview_provinces_of(catalog.owners, s, catalog.province_profiles.size()))
				if(catalog.owners[p] == s) { auto const& d = catalog.province_profiles[p].development; dev += d[0] + d[1] + d[2]; }
			if(dev > best_dev) { best_dev = dev; best = s; }
		}
		if(best) {
			c.annexing = best; c.annex_progress = 0; c.annex_started = catalog.today;
			if(debug) std::fprintf(stderr, "ai annex %s %s start cost %d\n", c.tag.c_str(), catalog.countries[best].tag.c_str(), preview_annex_cost(catalog, o, best));
		}
	}
	return changed;
}
}
}
