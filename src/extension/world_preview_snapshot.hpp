#pragma once
#include <algorithm>
#include <execution>
#include <tuple>
#include <utility>
#include <vector>

#include "world_preview_catalog.hpp"

// The interface's snapshot of the simulation (Mercator's threading, not an EU4 rule). With the simulation on its own
// thread there are two catalogs: the authoritative one the days change, and the one the interface draws. They share
// everything the simulation changes ("transferred" members); each keeps its own copy of what never changes after
// loading (copying it would only cost time) and of what only the interface writes (map palettes, label paths): the
// "kept" members below. A kept member must never be written by the simulation or by a player command: a command runs
// on the authoritative catalog with the interface's kept members in place (preview_catalog_swap), so the interface
// sees its effect, and the simulation never reads them. Missing a member here only costs copying time; listing one
// the simulation writes would lose its changes, so only list what is static or interface-only.
namespace extension {

// Applies f to each kept member of two catalogs, pairwise.
template<class F>
void preview_for_kept_members(preview_catalog& a, preview_catalog& b, F&& f) {
	// Interface-only: written by the map's palette and label code (update_province_palette, refresh_territory_labels).
	f(a.political_colors, b.political_colors);
	f(a.occupation_colors, b.occupation_colors);
	f(a.occupations, b.occupations);
	f(a.palettes, b.palettes);
	f(a.label_paths, b.label_paths);
	f(a.label_points, b.label_points);
	// Static after loading: interface documents and art, map decoration, texts.
	f(a.interface_layouts, b.interface_layouts);
	f(a.interface_sprites, b.interface_sprites);
	f(a.sounds, b.sounds);
	f(a.interface_shields, b.interface_shields);
	f(a.interface_diagnostics, b.interface_diagnostics);
	f(a.models, b.models);
	f(a.foliage, b.foliage);
	f(a.foliage_tiles, b.foliage_tiles);
	f(a.ground_objects, b.ground_objects);
	f(a.sites, b.sites);
	f(a.province_name_sets, b.province_name_sets);
	f(a.province_texts, b.province_texts);
	f(a.event_texts, b.event_texts);
	f(a.modifier_texts, b.modifier_texts);
	f(a.trade_route_curves, b.trade_route_curves);
	f(a.bookmarks, b.bookmarks);
	f(a.bookmark_countries, b.bookmark_countries);
	// Static after loading: definitions, which only the import writes (eu4_preview_import.hpp).
	f(a.culture_names, b.culture_names);
	f(a.culture_group_names, b.culture_group_names);
	f(a.named_modifiers, b.named_modifiers);
	f(a.country_event_index, b.country_event_index);
	f(a.once_only_events, b.once_only_events);
	f(a.reform_data_by_key, b.reform_data_by_key);
	f(a.scripted_triggers, b.scripted_triggers);
	f(a.scripted_effects, b.scripted_effects);
	f(a.great_project_defs, b.great_project_defs);
}

// A country's label placement, which the interface computes (refresh_territory_labels) inside the country entry.
struct preview_country_label_fields {
	uint32_t first_path = 0, last_path = 0;
	bool has_label_anchor = false;
	glm::vec2 label_anchor{};
};

// to = from on several threads. Each entry is assigned on its own, so the result is that of a plain assignment.
template<class T>
void preview_copy_entries(std::vector<T>& to, std::vector<T> const& from) {
	to.resize(from.size());
	std::for_each(std::execution::par, to.begin(), to.end(), [&](T& entry) { entry = from[size_t(&entry - to.data())]; });
}

// view <- sim for the transferred members. The view keeps its kept members and its countries' label fields; countries
// new in sim get sim's label fields (none yet: the interface lays out their labels when they first own land).
inline void preview_catalog_publish(preview_catalog& view, preview_catalog& sim) {
	std::vector<preview_country_label_fields> labels;
	labels.reserve(view.countries.size());
	for(auto const& c : view.countries) labels.push_back({c.first_path, c.last_path, c.has_label_anchor, c.label_anchor});
	// The kept members are moved out of both sides so the assignment does not copy them, then moved back.
	preview_catalog view_kept, sim_kept;
	preview_for_kept_members(view_kept, view, [](auto& to, auto& from) { to = std::move(from); });
	preview_for_kept_members(sim_kept, sim, [](auto& to, auto& from) { to = std::move(from); });
	// The AI's lists are simulation-only: not copied to the interface.
	auto ai_lists = std::move(sim.ai_lists);
	// The countries and provinces, most of the copy, are set aside too and copied on several threads.
	auto view_countries = std::move(view.countries), sim_countries = std::move(sim.countries);
	auto view_provinces = std::move(view.province_profiles), sim_provinces = std::move(sim.province_profiles);
	view = sim;
	sim.ai_lists = std::move(ai_lists);
	preview_copy_entries(view_countries, sim_countries);
	preview_copy_entries(view_provinces, sim_provinces);
	view.countries = std::move(view_countries);
	sim.countries = std::move(sim_countries);
	view.province_profiles = std::move(view_provinces);
	sim.province_profiles = std::move(sim_provinces);
	preview_for_kept_members(view, view_kept, [](auto& to, auto& from) { to = std::move(from); });
	preview_for_kept_members(sim, sim_kept, [](auto& to, auto& from) { to = std::move(from); });
	for(size_t i = 0; i < labels.size() && i < view.countries.size(); ++i) {
		auto& c = view.countries[i];
		c.first_path = labels[i].first_path;
		c.last_path = labels[i].last_path;
		c.has_label_anchor = labels[i].has_label_anchor;
		c.label_anchor = labels[i].label_anchor;
	}
}

// Exchanges the transferred members of two catalogs, each keeping its kept members. Swapping twice restores both.
inline void preview_catalog_swap(preview_catalog& a, preview_catalog& b) {
	std::swap(a, b);
	preview_for_kept_members(a, b, [](auto& x, auto& y) { std::swap(x, y); });
}
} // namespace extension
