#pragma once
// Day-zero check (MERCATOR_IMPORT_STATE=<file>, written by tools/eu4_parity/save_state.py from an EU4 save): the save's
// inputs are laid over Mercator's state, the static modifiers scaled by them are reapplied and the economy recomputed,
// without advancing time, so the derived values the exact dump writes measure the formulas alone. Only inputs are
// imported; derived values (incomes, maximum manpower, unrest ...) are never read from the save. What is not imported
// is reported (stderr), not filled in:
//  - a province whose owner is a country Mercator holds without land (it would need the country set up: capital, rulers);
//  - technology levels that differ (the technologies' modifiers are applied as they are gained);
//  - a country modifier whose name Mercator does not know;
//  - an advisor the save seats without a definition in its history (save_state.py counts them);
//  - everything the state file has no line for (rulers, province modifiers, buildings, merchants, subjects ...).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace extension {
namespace {

struct preview_import_report {
	unsigned provinces = 0, countries = 0, trade_power = 0;
	unsigned owner_changed = 0, owner_unknown = 0, owner_landless = 0, tech_differs = 0, node_unknown = 0, unknown_lines = 0;
	unsigned modifiers_kept = 0, modifiers_added = 0, modifiers_removed = 0, modifiers_unknown = 0;
	unsigned advisors_seated = 0, advisors_unknown = 0;
	unsigned relations = 0, relations_unknown = 0, reforms_changed = 0, government_differs = 0;
	unsigned estates = 0, estates_unknown = 0, privileges_granted = 0, privileges_revoked = 0, privileges_unknown = 0;
};

inline preview_import_report preview_import_save_state(preview_catalog& catalog, char const* path) {
	preview_import_report report;
	std::ifstream in(path);
	if(!in) { std::fprintf(stderr, "MERCATOR_IMPORT_STATE: cannot open %s\n", path); return report; }
	std::unordered_map<unsigned, size_t> province_of;
	for(size_t p = 1; p < catalog.province_profiles.size(); ++p) province_of[catalog.province_profiles[p].original_id] = p;
	std::unordered_map<std::string, size_t> node_of;
	for(size_t n = 1; n < catalog.trade_node_names.size(); ++n) {
		std::string name;
		for(const auto ch : catalog.trade_node_names[n]) name += char(ch);
		node_of[name] = n;
	}
	const auto country_of = [&](std::string const& tag) -> unsigned {
		const auto f = catalog.tag_index.find(tag);
		return f == catalog.tag_index.end() ? 0u : unsigned(f->second);
	};
	std::vector<std::unordered_map<unsigned, double>> node_power;
	std::vector<std::vector<std::pair<std::string, int>>> country_modifiers(catalog.countries.size());
	std::vector<bool> modifiers_listed(catalog.countries.size(), false);
	std::vector<std::vector<preview_country::advisor>> seated(catalog.countries.size());
	struct relation { std::string kind; unsigned first = 0, second = 0; int day = 0; };
	std::vector<relation> relations;
	struct estate_line { std::string key; double loyalty = 0, land = 0; };
	std::vector<std::vector<estate_line>> estates(catalog.countries.size());
	std::vector<std::vector<std::pair<std::string, int>>> privileges(catalog.countries.size());
	std::unordered_map<unsigned, std::string> unseen_owner;
	for(std::string line; std::getline(in, line);) {
		std::istringstream words(line);
		std::string kind, who, key;
		words >> kind >> who >> key;
		if(kind == "p") {
			const auto f = province_of.find(unsigned(std::atoi(who.c_str())));
			if(f == province_of.end() || f->second >= catalog.owners.size()) { ++report.unknown_lines; continue; }
			const size_t p = f->second;
			auto& profile = catalog.province_profiles[p];
			if(key == "owner" || key == "controller") {
				std::string tag;
				words >> tag;
				const unsigned c = country_of(tag);
				if(!c) { ++report.owner_unknown; continue; }
				if(key == "owner") {
					if(catalog.owners[p] == c) continue;
					if(!catalog.countries[c].owned) { ++report.owner_landless; continue; }
					catalog.owners[p] = c;
					++report.owner_changed;
				} else if(p < catalog.controllers.size()) {
					catalog.controllers[p] = c;
				}
			} else if(key == "dev") {
				double tax = 0, production = 0, manpower = 0;
				words >> tax >> production >> manpower;
				profile.development = {int(std::lround(tax)), int(std::lround(production)), int(std::lround(manpower))};
				++report.provinces;
			} else if(key == "autonomy") {
				words >> profile.local_autonomy;
			} else {
				++report.unknown_lines;
			}
		} else if(kind == "c") {
			const unsigned id = country_of(who);
			if(!id) { ++report.unknown_lines; continue; }
			modifiers_listed[id] = true; // a country the save lists: its modifier list is the save's, even when empty
			auto& k = catalog.countries[id];
			if(key == "tech") {
				std::array<unsigned, 3> tech{};
				words >> tech[0] >> tech[1] >> tech[2];
				if(tech != k.tech) ++report.tech_differs;
				continue;
			}
			double x = 0;
			words >> x;
			if(key == "luck") {
				// The save's lucky nations replace the start's choice: the static modifier luck moves with them.
				if((x != 0) != k.lucky)
					for(auto const& [m, v] : catalog.luck_modifiers) k.start_modifiers[m] += x != 0 ? v : -v;
				k.lucky = x != 0;
				continue;
			}
			if(key == "stability") k.stability = x;
			else if(key == "prestige") k.prestige = x;
			else if(key == "legitimacy") k.legitimacy = x;
			else if(key == "mercantilism") k.mercantilism = x;
			else if(key == "army_tradition") k.military.army_tradition = x;
			else if(key == "navy_tradition") k.navy_tradition = x;
			else if(key == "corruption") k.corruption = x;
			else if(key == "war_exhaustion") k.war_exhaustion = x;
			else if(key == "treasury") k.military.treasury = x;
			else if(key == "manpower") k.military.manpower = x * 1000.0; // the save holds thousands of men
			else if(key == "sailors") k.military.sailors = x;
			else if(key == "land_maintenance") k.land_maintenance = x; // the budget sliders (the AI moves them monthly)
			else if(key == "naval_maintenance") k.naval_maintenance = x;
			else if(key == "root_out_corruption_slider") k.root_out_slider = x;
			else { ++report.unknown_lines; continue; }
			++report.countries;
		} else if(kind == "cm") {
			const unsigned id = country_of(who);
			if(!id) { ++report.unknown_lines; continue; }
			int left = -1;
			words >> left;
			country_modifiers[id].push_back({key, left});
		} else if(kind == "adv") {
			// adv TAG TYPE SKILL FEMALE DATE CULTURE RELIGION (key holds TYPE)
			const unsigned id = country_of(who);
			const auto* type = preview_advisor_type(catalog, key);
			if(!id || !type) { ++report.advisors_unknown; continue; }
			preview_country::advisor a;
			int female = 0;
			std::string date, culture, religion;
			words >> a.skill >> female >> date >> culture >> religion;
			a.type = key;
			a.category = type->category;
			a.female = female != 0;
			a.since = preview_calendar_days(preview_history_date(date)) - catalog.start_days;
			if(culture != "-") a.culture = culture;
			if(religion != "-") a.religion = religion;
			a.name = L"-";
			seated[id].push_back(std::move(a));
		} else if(kind == "est" || kind == "priv") {
			const unsigned id = country_of(who);
			if(!id) { ++report.unknown_lines; continue; }
			if(kind == "est") {
				estate_line e{key};
				words >> e.loyalty >> e.land;
				estates[id].push_back(std::move(e));
			} else {
				std::string date;
				words >> date;
				privileges[id].push_back({key, preview_calendar_days(preview_history_date(date)) - catalog.start_days});
			}
		} else if(kind == "dip") {
			// dip KIND FIRST SECOND DATE (who holds KIND, key FIRST)
			std::string second, date;
			words >> second >> date;
			relation r{who, country_of(key), country_of(second), preview_calendar_days(preview_history_date(date)) - catalog.start_days};
			if(!r.first || !r.second) { ++report.relations_unknown; continue; }
			relations.push_back(std::move(r));
		} else if(kind == "ref") {
			// ref TAG GOVERNMENT REFORM ... (key holds GOVERNMENT)
			const unsigned id = country_of(who);
			if(!id) { ++report.unknown_lines; continue; }
			auto& k = catalog.countries[id];
			if(key != k.government_key) { ++report.government_differs; continue; }
			std::vector<std::string> reforms;
			for(std::string r; words >> r;) reforms.push_back(r);
			if(const auto basic = catalog.basic_reform_of.find(k.government_key); basic != catalog.basic_reform_of.end())
				std::erase(reforms, basic->second); // Mercator keeps the basic reform apart (preview_set_reforms adds it)
			if(reforms != k.reform_keys) { preview_set_reforms(catalog, id, std::move(reforms)); ++report.reforms_changed; }
		} else if(kind == "np") {
			const auto n = node_of.find(who);
			const unsigned c = country_of(key);
			double x = 0;
			words >> x;
			if(n == node_of.end() || !c) { ++report.node_unknown; continue; }
			if(node_power.size() < catalog.trade_node_names.size()) node_power.resize(catalog.trade_node_names.size());
			node_power[n->second][c] = x;
			++report.trade_power;
		} else if(!kind.empty()) {
			++report.unknown_lines;
		}
	}
	// Country modifiers (events, decisions): each listed country's list becomes the save's. Mercator's own that the save
	// lacks are removed, the save's that Mercator lacks are added for the days they have left (-1 permanent).
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		if(!modifiers_listed[id]) continue;
		auto const& wanted = country_modifiers[id];
		std::vector<std::string> drop;
		for(auto const& m : catalog.countries[id].timed_modifiers)
			if(std::ranges::find(wanted, m.name, &std::pair<std::string, int>::first) == wanted.end()) drop.push_back(m.name);
		for(auto const& name : drop) { preview_remove_country_modifier(catalog, id, name); ++report.modifiers_removed; }
		for(auto const& [name, left] : wanted) {
			if(preview_has_country_modifier(catalog.countries[id], name)) { ++report.modifiers_kept; continue; }
			if(preview_add_country_modifier(catalog, id, name, catalog.today, left)) ++report.modifiers_added;
			else ++report.modifiers_unknown;
		}
	}
	// Advisors: each listed country's seats become the save's (their type modifiers move with them; no price is paid).
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		if(!modifiers_listed[id]) continue;
		auto& k = catalog.countries[id];
		for(size_t seat = 0; seat < k.advisors.size(); ++seat) preview_fire_advisor(catalog, k, seat);
		for(auto& a : seated[id]) {
			k.advisor_pool.push_back(a);
			if(preview_hire_advisor(catalog, k, k.advisor_pool.size() - 1, catalog.today, 0.0)) ++report.advisors_seated;
		}
	}
	// Diplomacy: alliances, royal marriages, guarantees and trade power transfers become the save's for every country.
	for(auto& k : catalog.countries) { k.allies.clear(); k.royal_marriages.clear(); k.guaranteed_by.clear(); k.transfer_trade_to = 0; k.transfer_trade_day = 0; }
	for(auto const& r : relations) {
		auto& a = catalog.countries[r.first];
		auto& b = catalog.countries[r.second];
		if(r.kind == "alliance") { a.allies.push_back(r.second); b.allies.push_back(r.first); }
		else if(r.kind == "royal_marriage") { a.royal_marriages.push_back(r.second); b.royal_marriages.push_back(r.first); }
		else if(r.kind == "guarantee") b.guaranteed_by.push_back(r.first);
		else if(r.kind == "transfer_trade_power") { a.transfer_trade_to = r.second; a.transfer_trade_day = std::min(r.day, int(catalog.today)); }
		else { ++report.relations_unknown; continue; }
		++report.relations;
	}
	// Estates: privileges become the save's (revoked and granted with their effects, as the AI would), then each estate's
	// land (moving its influence by preview_estate_land_moved) and loyalty are set, crown land is what the estates do not
	// hold, and the estate and crown land modifiers are resynced.
	for(unsigned id = 1; id < catalog.countries.size(); ++id) {
		if(!modifiers_listed[id]) continue;
		auto& k = catalog.countries[id];
		const auto def_of = [&](std::string const& key) -> preview_catalog::privilege_def const* {
			const auto f = std::ranges::find(catalog.privilege_defs, key, &preview_catalog::privilege_def::key);
			return f == catalog.privilege_defs.end() ? nullptr : &*f;
		};
		auto const& wanted = privileges[id];
		const auto held = k.privilege_keys;
		for(auto const& key : held)
			if(std::ranges::find(wanted, key, &std::pair<std::string, int>::first) == wanted.end())
				if(const auto* def = def_of(key)) { preview_revoke_privilege(catalog, id, *def); ++report.privileges_revoked; }
		for(auto const& [key, day] : wanted) {
			const auto* def = def_of(key);
			if(!def) { ++report.privileges_unknown; continue; }
			if(std::ranges::find(k.privilege_keys, key) == k.privilege_keys.end()) { preview_grant_privilege(catalog, id, *def); ++report.privileges_granted; }
			k.privilege_granted[key] = day;
		}
		for(auto const& e : estates[id]) {
			const auto at = size_t(std::ranges::find(k.estate_keys, e.key) - k.estate_keys.begin());
			if(at >= k.estate_land.size() || at >= k.estate_loyalty.size()) { ++report.estates_unknown; continue; }
			const double before = k.estate_land[at];
			k.estate_land[at] = e.land;
			preview_estate_land_moved(k, at, before);
			k.estate_loyalty[at] = e.loyalty;
			++report.estates;
		}
		if(!estates[id].empty()) {
			double held_land = 0;
			for(const double x : k.estate_land) held_land += x;
			k.crown_land = std::clamp(100.0 - held_land, 0.0, 100.0);
		}
	}
	preview_sync_estate_modifiers(catalog);
	// The static modifiers scaled by the imported values, applied as the change since last applied (the same steps the
	// monthly updates take: preview_apply_prestige_and_marriages, preview_apply_level_modifiers, the corruption and war
	// exhaustion statics of preview_corruption_month / preview_war_exhaustion_month, the root-out slider's modifiers).
	preview_apply_prestige_and_marriages(catalog);
	preview_apply_level_modifiers(catalog);
	for(auto& k : catalog.countries) {
		if(const double share = k.corruption / 100.0, delta = share - k.corruption_applied; delta != 0) {
			for(auto const& [key, value] : catalog.corruption_modifiers) k.start_modifiers[key] += value * delta;
			k.corruption_applied = share;
		}
		if(const double u = preview_root_out_share(catalog, k); u != k.root_out_applied) {
			for(auto const& [key, value] : catalog.root_out_modifiers) k.start_modifiers[key] += value * (u - k.root_out_applied);
			k.root_out_applied = u;
		}
		if(const double delta = k.war_exhaustion - k.war_exhaustion_applied; delta != 0) {
			for(auto const& [key, value] : catalog.war_exhaustion_modifiers) k.start_modifiers[key] += value * delta;
			k.war_exhaustion_applied = k.war_exhaustion;
		}
	}
	if(report.owner_changed) preview_update_overextension(catalog);
	preview_aggregate_economy(catalog);
	preview_refresh_trade(catalog);
	// The save's node powers replace Mercator's for what reads them downstream (the merchant republics' goods bonus), so
	// production is measured apart from trade power; the trade dump recomputes trade power from the inputs itself.
	if(report.trade_power) {
		catalog.trade_node_power = std::move(node_power);
		catalog.trade_node_power.resize(catalog.trade_node_names.size());
	}
	preview_aggregate_economy(catalog);
	std::fprintf(stderr, "MERCATOR_IMPORT_STATE: %u province developments, %u country values, %u node powers; owners changed %u, "
		"country modifiers kept %u, added %u, removed %u, advisors seated %u, reforms changed %u, relations %u, estates %u, privileges granted %u, revoked %u; "
		"not imported: government differs %u, relation unknown %u, estate unknown %u, privilege unknown %u, advisor unknown %u, owner unknown %u, "
		"owner without land %u, technology differs %u, node unknown %u, modifier unknown %u, other lines %u\n",
		report.provinces, report.countries, report.trade_power, report.owner_changed, report.modifiers_kept, report.modifiers_added,
		report.modifiers_removed, report.advisors_seated, report.reforms_changed, report.relations, report.estates, report.privileges_granted, report.privileges_revoked,
		report.government_differs, report.relations_unknown, report.estates_unknown, report.privileges_unknown, report.advisors_unknown, report.owner_unknown, report.owner_landless, report.tech_differs, report.node_unknown,
		report.modifiers_unknown, report.unknown_lines);
	return report;
}
}
}
