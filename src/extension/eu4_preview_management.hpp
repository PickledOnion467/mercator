#pragma once
#include "eu4_preview_definitions.hpp"

namespace extension {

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
	for(auto const& relation : snapshot.international.active_relations) {
		const auto first = country_id(relation.first), second = country_id(relation.second);
		const auto type = [&](bool first_party) -> std::wstring {
			if(relation.kind == "dependency") return first_party ? L"Subject" : L"Overlord";
			if(relation.kind == "union") return first_party ? L"Junior union partner" : L"Senior union partner";
			if(relation.kind == "alliance") return L"Ally";
			if(relation.kind == "guarantee") return first_party ? L"Guarantees" : L"Guaranteed by";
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
	}
	for(auto& panel : catalog.management) {
		std::ranges::sort(panel.relations);
		panel.relations.erase(std::unique(panel.relations.begin(), panel.relations.end()), panel.relations.end());
	}
}

} // namespace extension
