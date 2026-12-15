#pragma once
// EU4's alerts (graphics/alertmanager.cpp): the banners under the top bar.
//
// - Ids (FUN_140df20f0 registers each name with FUN_140df5500): 0 alert_bankrupt ... 113 edict_set_for_too_long. The id
//   is also the GFX_alerticons frame (FUN_140e06fb0 sets frame id + 1, 1-based; 114 frames).
// - Category per name from common/alerts.txt (HIGH, MEDIUM, LOW, DISABLED), which also names each category's banner
//   (icon = { HIGH = GFX_alerticon_banner ... }) and sound (new_alert).
// - Tooltip: localisation "<name>_instant" (title) and "<name>_delayed" (text), then ALERT_RIGHTCLICK.
//
// The conditions below are Mercator's, not traced from each alert's own check function (FUN_140e075b0 is
// alert_national_decisions'; the others are not read yet). Each is written to the alert's tooltip text. Alerts with no
// condition here never show.
#include "world_preview_catalog.hpp"
#include "eu4_preview_events.hpp"
#include "eu4_preview_disasters.hpp"
#include <array>
#include <string_view>
#include <vector>

namespace extension {

inline constexpr std::array<std::string_view, 114> preview_alert_names{
	"alert_bankrupt", "alert_low_maintenance", "alert_unlawful_territory", "alert_idea_slot", "alert_advisor_slot", "alert_loan_due",
	"alert_country_at_war", "alert_casus_belli_will_expire", "alert_truce_will_expire", "alert_diplo_annexing", "alert_build_province_improvement", "alert_troops_in_foreign_territory",
	"alert_rebel_faction_uprising", "alert_national_decisions", "alert_incoming_disaster", "alert_disputed_succession", "alert_claim_defender_of_the_faith", "alert_losing_innovativeness",
	"alert_superior_unit_type", "alert_no_native_policy", "alert_blockade", "alert_max_monarch_power", "alert_mission_can_be_completed", "alert_invest_in_tech",
	"alert_max_loans", "alert_no_mercs", "alert_idea_group_slot", "alert_reinforcing_units", "alert_rebels_enforce_demands", "alert_uncontested_claims",
	"alert_high_overextension", "alert_high_war_exhaustion", "alert_too_many_leaders", "alert_call_to_peace", "alert_can_vote_for_cardinal", "alert_can_convert_province",
	"alert_over_diplomatic_relations", "alert_can_intervene_in_war", "alert_can_migrate", "", "", "alert_high_liberty_desire",
	"alert_too_few_rivals", "alert_fervor", "alert_risk_of_union", "alert_no_deity", "alert_foreign_heir", "alert_high_unrest",
	"alert_costly_trade_embargoes", "alert_lack_of_parliament_debate", "alert_too_few_seats_of_parliament", "alert_can_upgrade_government", "alert_religious_reform", "alert_mothballed_forts",
	"alert_pick_church_aspect", "alert_explorer_ready", "alert_can_core_province", "alert_can_call_allies", "alert_low_stability", "alert_disloyal_estate",
	"alert_revolution_can_be_lost", "alert_alliance_breaking", "alert_unconditional_surrender", "alert_low_crown_lands", "alert_corruption_growing", "alert_corruption_high",
	"alert_condottieri_at_peace", "alert_condottieri_can_be_cancelled", "alert_condottieri_low_participation", "alert_can_make_state", "alert_leaving_great_power", "alert_condottieri_ai_hire",
	"alert_can_embrace", "alert_no_fetishist_cult", "alert_pick_blessing", "alert_high_naval_attrition", "alert_age_ending_soon", "alert_age_can_spend_splendor",
	"alert_can_enact_decree", "alert_can_use_trade_policy", "alert_can_invite_scholar", "alert_can_set_naval_doctrine", "alert_can_enact_government_reform", "",
	"alert_trade_company_investment", "alert_has_free_policy", "alert_can_embrace_revolution", "alert_mercenary_company_low_manpower", "alert_piety_interaction", "alert_can_claim_revolution",
	"alert_expiring_agenda", "alert_imperial_incident", "alert_enact_golden_bull", "merchant_idle", "regency_close_to_ending", "enemy_invasion_imminent",
	"great_project_can_be_built", "should_migrate", "can_become_hegemon", "federation_cohesion_maxed_out", "hostile_siege", "army_avoiding_strong_rebels",
	"great_project_can_be_upgraded", "alert_can_join_coalition", "alert_can_use_government_interaction", "can_celebrate_festival", "has_slacken_on", "can_upgrade_trade_centre",
	"can_estate_interaction", "can_estate_seize_land", "can_estate_call_diet", "can_estate_sell_land", "missionary_unable_to_convert", "edict_set_for_too_long",
};

enum class preview_alert_category : uint8_t { high = 0, medium = 1, low = 2, disabled = 3 };

// common/alerts.txt: alerts = { <name> = { category = HIGH } }; icon/sound per category. Unknown names are ignored (EU4
// logs "Broken Alert definitions file"); an alert the file leaves out stays disabled.
inline void preview_read_alerts(mercator::eu4::script::Document const& doc, preview_catalog& catalog) {
	for(uint32_t top = doc.nodes[0].first_child; top; top = doc.nodes[top].next_sibling) {
		auto const& t = doc.nodes[top];
		if(!t.block) continue;
		if(t.key == "alerts") {
			for(uint32_t a = t.first_child; a; a = doc.nodes[a].next_sibling) {
				const auto name = std::ranges::find(preview_alert_names, std::string_view(doc.nodes[a].key));
				if(name == preview_alert_names.end() || name->empty()) continue;
				for(uint32_t f = doc.nodes[a].first_child; f; f = doc.nodes[f].next_sibling)
					if(!doc.nodes[f].block && doc.nodes[f].key == "category") {
						auto const& v = doc.nodes[f].value;
						catalog.alert_categories[size_t(name - preview_alert_names.begin())] = uint8_t(
							v == "HIGH" ? preview_alert_category::high : v == "MEDIUM" ? preview_alert_category::medium :
							v == "LOW" ? preview_alert_category::low : preview_alert_category::disabled);
					}
			}
		} else if(t.key == "icon" || t.key == "sound") {
			for(uint32_t f = t.first_child; f; f = doc.nodes[f].next_sibling) {
				auto const& k = doc.nodes[f].key;
				const int level = k == "HIGH" ? 0 : k == "MEDIUM" ? 1 : k == "LOW" ? 2 : -1;
				if(level < 0) continue;
				std::string v = doc.nodes[f].value;
				std::erase(v, '"');
				(t.key == "icon" ? catalog.alert_banners : catalog.alert_sounds)[size_t(level)] = std::move(v);
			}
		}
	}
}

// The countries alert_disputed_succession lists (see preview_player_alerts).
inline std::vector<unsigned> preview_disputed_successions(preview_catalog const& catalog, unsigned player) {
	std::vector<unsigned> out;
	auto const& c = catalog.countries[player];
	if(!c.gov_heir || c.ruler_dynasty.empty()) return out;
	for(unsigned k = 1; k < catalog.countries.size(); ++k) {
		auto const& t = catalog.countries[k];
		if(k == player || !t.owned || !t.gov_heir || t.gov_elective || !t.heir.empty() || t.ruler.empty()) continue;
		if(t.ruler_dynasty == c.ruler_dynasty) out.push_back(k);
	}
	return out;
}

// The player's alerts today: ids whose condition holds (disabled categories left out).
inline std::vector<unsigned> preview_player_alerts(preview_catalog const& catalog, unsigned player, int year, int today) {
	std::vector<unsigned> out;
	if(!player || player >= catalog.countries.size() || !catalog.countries[player].owned) return out;
	auto const& c = catalog.countries[player];
	const auto add = [&](unsigned id) {
		if(id < catalog.alert_categories.size() && catalog.alert_categories[id] != uint8_t(preview_alert_category::disabled)) out.push_back(id);
	};
	// 4 alert_advisor_slot: a seat with no advisor.
	if(std::ranges::any_of(c.advisors, [](auto const& a) { return !a.has_value(); })) add(4);
	// 6 alert_country_at_war.
	if(std::ranges::any_of(catalog.wars, [&](auto const& w) {
		return std::ranges::find(w.attackers, player) != w.attackers.end() || std::ranges::find(w.defenders, player) != w.defenders.end(); }))
		add(6);
	// 13 alert_national_decisions: a decision whose potential and allow hold.
	{
		const preview_trigger_scope scope{&catalog, player, year};
		for(auto const& d : catalog.decisions) {
			if(!d.effect) continue;
			auto const& doc = *catalog.event_documents[d.document];
			if(d.potential && preview_eval_trigger(doc, d.potential, scope) != true) continue;
			if(d.allow && preview_eval_trigger(doc, d.allow, scope) != true) continue;
			add(13);
			break;
		}
	}
	// 14 alert_incoming_disaster (case 0xe of FUN_140df5860): a disaster not running whose potential holds, that is
	// moving (func_0x1403e1ab0, read as +0xcc8) and rises this month (FUN_14047c240 above 0).
	if(!preview_looming_disasters(catalog, player).empty()) add(14);
	// 15 alert_disputed_succession (case 0xf of FUN_140df5860): the player's government has heirs (FUN_1407ac1a0), and
	// another country with heirs, not elective (FUN_1407ac4c0), whose ruler is of the player's ruler's dynasty
	// (FUN_140099a80 on +0xf30) has no heir. Not here: the player's own heir test (FUN_14009a3b0), FUN_1407abf60, the
	// capital check (+0x959 & 0x10) and the vtable +0x58 test on the target's ruler.
	if(!preview_disputed_successions(catalog, player).empty()) add(15);
	// 21 alert_max_monarch_power: a power at NCountry.MAX_MONARCH_POWER.
	{
		const double cap = catalog.defines.get("NCountry.MAX_MONARCH_POWER", 999.0);
		if(std::ranges::any_of(c.military.power, [&](double p) { return p >= cap; })) add(21);
	}
	// 42 alert_too_few_rivals: fewer than NDiplomacy.NUM_POSSIBLE_RIVALS rivals while a candidate is left.
	if(int(c.rivals.size()) < catalog.defines.get_int("NDiplomacy.NUM_POSSIBLE_RIVALS", 3) &&
			std::ranges::any_of(c.ai_rival_candidates, [&](auto const& r) { return std::ranges::none_of(c.rivals, [&](auto const& x) { return x.first == r.first; }); }))
		add(42);
	// 93 merchant_idle (case 0x5d of FUN_140df5860): a merchant not placed, and a node where the country has trade power
	// (FUN_140b5c010) and no merchant of its own (FUN_140b593b0). Not here: the steer lock (FUN_1406ff430) and the
	// rest of FUN_140b5c010's conditions.
	if(double(c.merchants_placed.size()) < std::floor(preview_country_modifier(c, "merchants"))) {
		for(size_t n = 1; n < catalog.trade_node_power.size(); ++n) {
			const auto power = catalog.trade_node_power[n].find(player);
			if(power == catalog.trade_node_power[n].end() || power->second <= 0) continue;
			if(std::ranges::any_of(c.merchants_placed, [&](auto const& m) { return m.node == n; })) continue;
			add(93);
			break;
		}
	}
	// 109-111: the crown land interactions seize_land, summon_the_diet and sale_of_titles, when their trigger holds and
	// their cooldown has passed (as preview_ai_pick_crown_land_interaction asks).
	if(!c.estate_keys.empty()) {
		const preview_trigger_scope scope{&catalog, player, year, 0, player};
		for(auto const& it : catalog.crown_land_interactions) {
			const unsigned id = it.key == "seize_land" ? 109 : it.key == "summon_the_diet" ? 110 : it.key == "sale_of_titles" ? 111 : 0;
			if(!id) continue;
			if(const auto ready = c.interaction_ready.find(it.key); ready != c.interaction_ready.end() && ready->second > today) continue;
			if(it.trigger && preview_eval_trigger(*catalog.event_documents[it.document], it.trigger, scope) != true) continue;
			add(id);
		}
	}
	// FUN_140df5860 goes through the alerts by id, so a new alert lands after those with lower ids of its category.
	std::ranges::sort(out);
	return out;
}

}
