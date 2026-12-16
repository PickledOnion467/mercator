#pragma once
#include <string_view>
#include "eu4_preview_definitions.hpp"

namespace extension {
using namespace std::string_view_literals;

inline void read_preview_management(preview_catalog& catalog, mercator::eu4::Scenario const& snapshot,
		std::unordered_map<std::string_view, unsigned> const& tags, auto const& local_name) {
	catalog.management.resize(snapshot.countries.size());
	for(size_t id = 1; id < snapshot.countries.size(); ++id) {
		auto const& country = snapshot.countries[id];
		auto& panel = catalog.management[id];
		panel.government = country.government.empty() ? L"Government type unavailable" : local_name(country.government, true);
		if(country.rank) panel.government += L" · Rank " + std::to_wstring(country.rank);
		const auto named_person = [&](std::wstring_view label, mercator::eu4::Person const& person) {
			if(person.name.empty()) return;
			panel.government += L"\r\n";
			panel.government += label;
			panel.government += preview_script_text(person.name);
			if(!person.dynasty.empty()) panel.government += L" · " + preview_script_text(person.dynasty);
		};
		named_person(L"Ruler · ", country.ruler);
		named_person(L"Heir · ", country.heir);
		if(!country.culture.empty()) panel.government += L"\r\nPrimary culture · " + local_name(country.culture, false);
		if(!country.religion.empty()) panel.government += L"\r\nState religion · " + local_name(country.religion, false);
		if(!country.technology_group.empty())
			panel.government += L"\r\nTechnology group · " + local_name(country.technology_group, false);

		for(auto const& leader : country.leaders) {
			if(leader.name.empty() || leader.from > snapshot.date || (leader.death && leader.death <= snapshot.date)) continue;
			auto title = local_name(leader.type, false);
			if(!title.empty()) title += L" · ";
			panel.leaders.push_back(title + preview_script_text(leader.name));
			const uint8_t type = leader.type == "admiral"sv ? 2 : leader.type == "conquistador"sv ? 3 : leader.type == "explorer"sv ? 4 : 1;
			const auto pip = [&](size_t i) { return uint8_t(std::clamp(leader.pips[i], 0, 12) + 1); };
			panel.leader_frames.push_back({type, pip(0), pip(1), pip(2), pip(3)});
			panel.roster.push_back({catalog.next_leader_id++, type, preview_script_text(leader.name), leader.pips,
				preview_calendar_days(leader.from), leader.death ? preview_calendar_days(leader.death) : INT_MAX});
		}
	}
	for(size_t id = 1; id < snapshot.provinces.size(); ++id) {
		const auto owner = snapshot.owner[id];
		if(!owner || !snapshot.map.provinces[id].pixel_count ||
				snapshot.map.provinces[id].sea || snapshot.map.provinces[id].lake) continue;
		auto& development = catalog.management.at(owner).development;
		const auto& province = snapshot.provinces[id];
		development[0] += province.base_tax;
		development[1] += province.base_production;
		development[2] += province.base_manpower;
	}
	const auto country_id = [&](std::string_view tag) {
		const auto found = tags.find(tag);
		return found != tags.end() ? found->second : 0u;
	};
	// EU4's diplomacy rows, in its order. In history files `first` is the ally, overlord, senior partner, guarantor.
	struct row_kind { std::string_view key, sprite; std::wstring_view label; };
	static constexpr std::array<row_kind, 9> rows{{
		{"allies", "GFX_diplomacy_alliances", L"Allies"},
		{"marriages", "GFX_diplomacy_royalmarriage", L"Royal marriages"},
		{"senior", "GFX_diplomacy_inunion", L"Senior union partner"},
		{"juniors", "GFX_diplomacy_leadunions", L"Junior union partners"},
		{"overlord", "GFX_diplomacy_amvassal", L"Overlord"},
		{"subjects", "GFX_diplomacy_leadvassal", L"Subjects"},
		{"guaranteeing", "GFX_diplomacy_guaranting", L"Guaranteeing"},
		{"guaranteed", "GFX_diplomacy_guaranteed", L"Guaranteed by"},
		{"marches", "GFX_diplomacy_leadmarch", L"Marches"}}};
	const auto link = [&](unsigned subject, unsigned other, std::string_view key) {
		if(!subject || !other || subject == other) return;
		auto& panel = catalog.management.at(subject);
		const auto kind = std::ranges::find(rows, key, &row_kind::key);
		auto row = std::ranges::find(panel.diplomacy, kind->sprite, &preview_diplomacy_row::sprite);
		if(row == panel.diplomacy.end()) {
			panel.diplomacy.push_back({std::string(kind->sprite), std::wstring(kind->label), {}});
			row = panel.diplomacy.end() - 1;
		}
		if(std::ranges::find(row->countries, other) == row->countries.end()) row->countries.push_back(other);
	};
	for(auto const& relation : snapshot.international.active_relations) {
		const auto first = country_id(relation.first), second = country_id(relation.second);
		if(relation.kind == "alliance"sv) { link(first, second, "allies"); link(second, first, "allies"); }
		else if(relation.kind == "royal_marriage"sv) { link(first, second, "marriages"); link(second, first, "marriages"); }
		else if(relation.kind == "union"sv) { link(first, second, "juniors"); link(second, first, "senior"); }
		else if(relation.kind == "march"sv) { link(first, second, "marches"); link(second, first, "overlord"); }
		else if(relation.kind == "vassal"sv || relation.kind == "dependency"sv) { link(first, second, "subjects"); link(second, first, "overlord"); }
		else if(relation.kind == "guarantee"sv) { link(first, second, "guaranteeing"); link(second, first, "guaranteed"); }
	}
	for(auto const& relation : snapshot.international.active_relations) {
		const auto first = country_id(relation.first), second = country_id(relation.second);
		const auto type = [&](bool first_party) -> std::wstring {
			if(relation.kind == "dependency"sv) return first_party ? L"Subject" : L"Overlord";
			if(relation.kind == "union"sv) return first_party ? L"Junior union partner" : L"Senior union partner";
			if(relation.kind == "alliance"sv) return L"Ally";
			if(relation.kind == "guarantee"sv) return first_party ? L"Guarantees" : L"Guaranteed by";
			return local_name(relation.kind, false);
		};
		const auto add = [&](unsigned subject, unsigned other, std::string_view other_tag, bool forward) {
			if(!subject) return;
			const auto& name = catalog.countries.at(other).name;
			auto label = type(forward) + L" · " + (name.empty() ? simple_fs::utf8_to_native(other_tag) : name);
			catalog.management[subject].relations.push_back(std::move(label));
		};
		add(first, second, relation.second, true);
		if(second != first) add(second, first, relation.first, false);
	}
	for(auto const& war : snapshot.international.active_wars) {
		const auto add_wars = [&](std::vector<std::string> const& side, std::wstring_view role) {
			for(auto const& tag : side) if(const auto id = country_id(tag)) {
				auto label = std::wstring(role) + L" · " +
					(war.name.empty() ? L"Unnamed war" : preview_script_text(war.name));
				catalog.management[id].wars.push_back(std::move(label));
			}
		};
		add_wars(war.attackers, L"Attacker");
		add_wars(war.defenders, L"Defender");
		// The war itself, for the military simulation (who may fight whom).
		preview_catalog::war active;
		active.name = war.name.empty() ? L"Unnamed war" : preview_script_text(war.name);
		for(auto const& tag : war.attackers) if(const auto id = country_id(tag)) active.attackers.push_back(id);
		for(auto const& tag : war.defenders) if(const auto id = country_id(tag)) active.defenders.push_back(id);
		if(!active.attackers.empty() && !active.defenders.empty()) {
			preview_war_sync_participants(active);
			catalog.wars.push_back(std::move(active));
		}
		for(auto const& attacker : war.attackers)
			for(auto const& defender : war.defenders) {
				const auto a = country_id(attacker), d = country_id(defender);
				if(!a || !d) continue;
				auto& a_enemies = catalog.management[a].enemies;
				auto& d_enemies = catalog.management[d].enemies;
				if(std::ranges::find(a_enemies, d) == a_enemies.end()) a_enemies.push_back(d);
				if(std::ranges::find(d_enemies, a) == d_enemies.end()) d_enemies.push_back(a);
			}
	}
	for(auto& panel : catalog.management)
		std::ranges::stable_sort(panel.diplomacy, {}, [&](preview_diplomacy_row const& row) {
			return std::ranges::find(rows, row.sprite, &row_kind::sprite) - rows.begin();
		});
	for(auto& panel : catalog.management) {
		std::ranges::sort(panel.relations);
		panel.relations.erase(std::unique(panel.relations.begin(), panel.relations.end()), panel.relations.end());
	}
}

} // namespace extension
