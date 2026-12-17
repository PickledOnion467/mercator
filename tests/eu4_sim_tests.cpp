// Gameplay rules under synthetic mod data: the defines table read through the mod overlay (common/defines.lua, the
// common/defines/ overrides, difficulty files, replace_path), and simulation steps whose behaviour must follow a modded
// define without recompiling. Fixtures: tests/fixtures/eu4_sim (a base game and two mods).
#include <filesystem>
#include <sstream>
#include <atomic>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <variant>
#include <glm/glm.hpp>
#include "simple_fs.hpp"
#include "constants.hpp"
#include "unordered_dense.h"
#include "dcon_generated.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "world_preview_seasons.hpp"
#include "world_preview_vegetation.hpp"
#include "world_preview_catalog.hpp"
#include "world_preview_clock.hpp"
#include "world_preview_snapshot.hpp"
#include "world_preview_campaign.hpp"
#include "eu4_preview_definitions.hpp"
#include "eu4_preview_ai_favors.hpp"
#include "eu4_preview_ai_claims.hpp"
// Definitions of functions the simulation headers declare ahead (as world_preview_win.cpp gets them).
#include "eu4_preview_military.hpp"
#include "eu4_preview_advisors.hpp"
#include "eu4_preview_technology.hpp"
#include "eu4_preview_military_sim.hpp"
#include "eu4_preview_ai_threat.hpp"
#include "eu4_preview_ai_spending.hpp"
#include "eu4_preview_colonies.hpp"
#include "eu4_preview_ai_buildings.hpp"
#include "eu4_preview_rulers.hpp"
#include "eu4_preview_ai_institutions.hpp"
#include "eu4_preview_ai_alliances.hpp"
#include "eu4_preview_ai_rivals.hpp"
#include "eu4_preview_alerts.hpp"
#include "eu4_preview_disasters.hpp"
#include "eu4_preview_great_projects.hpp"
#include "eu4_preview_parliament.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

// The trigger evaluator's one use of simple_fs (text for tooltips); the engine's version is in simple_fs_win.cpp,
// which brings the text system with it.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace simple_fs {
std::wstring utf8_to_native(std::string_view text) {
	if(text.empty()) return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
	std::wstring out(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), n);
	return out;
}
}

using namespace extension;
using namespace mercator::eu4;

static void expect(bool passed, char const* message) {
	if(!passed) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
	try {
		expect(argc == 2, "Expected the synthetic simulation fixture directory");
		const std::filesystem::path sim(argv[1]);
		// The simulation thread's snapshot (world_preview_snapshot.hpp): publishing copies what the simulation changes and
		// leaves the interface its palettes, label paths and label placement; a command's swap exchanges only the former.
		{
			preview_catalog view, authoritative;
			for(auto* c : {&view, &authoritative}) {
				c->countries.resize(3);
				c->owners = {0, 1, 2};
				c->political_colors = {0, 0, 0};
				c->label_paths.resize(1);
			}
			authoritative.owners[2] = 1;
			authoritative.countries[1].military.treasury = 250;
			authoritative.countries.resize(4); // a country released since the last publish
			authoritative.countries[1].first_path = 7;
			authoritative.political_colors[2] = 0xff0000ffu; // the simulation never writes these; a stale value must not arrive
			view.political_colors[2] = 0xff00ff00u;
			view.label_paths.resize(5);
			view.countries[1].first_path = 2;
			view.countries[1].last_path = 5;
			view.countries[1].has_label_anchor = true;
			preview_catalog_publish(view, authoritative);
			expect(view.owners[2] == 1 && view.countries.size() == 4 && view.countries[1].military.treasury == 250,
				"Publishing did not copy the simulation's state to the interface");
			expect(view.political_colors[2] == 0xff00ff00u && view.label_paths.size() == 5 && view.countries[1].first_path == 2 &&
				view.countries[1].last_path == 5 && view.countries[1].has_label_anchor,
				"Publishing overwrote the interface's palettes or label layout");
			expect(authoritative.political_colors[2] == 0xff0000ffu && authoritative.label_paths.size() == 1 && authoritative.owners[2] == 1,
				"Publishing changed the authoritative catalog");
			// A command runs on the authoritative state with the interface's own members in place, then swaps back.
			preview_catalog_swap(view, authoritative);
			expect(view.countries.size() == 4 && view.label_paths.size() == 5 && view.political_colors[2] == 0xff00ff00u &&
				authoritative.label_paths.size() == 1, "A command's swap moved the interface's own members");
			view.owners[1] = 2;
			view.political_colors[1] = 0xffabcdefu;
			preview_catalog_swap(view, authoritative);
			expect(authoritative.owners[1] == 2 && view.owners[1] == 1 && view.political_colors[1] == 0xffabcdefu,
				"A command's change did not reach the authoritative state, or the interface lost its palette change");
		}
		// Campaign capture and replacement (world_preview_campaign.hpp): a capture copies the state, not the kept content;
		// validation refuses other content, broken tables, a bad player or an unknown format, and accepts a good capture.
		{
			preview_catalog loaded;
			loaded.countries.resize(3);
			loaded.countries[1].tag = "AAA"; loaded.countries[2].tag = "BBB";
			loaded.province_profiles.resize(3);
			loaded.province_profiles[1].original_id = 1; loaded.province_profiles[2].original_id = 2;
			loaded.owners = {0, 1, 2};
			loaded.controllers = loaded.owners;
			loaded.label_paths.resize(4); // kept: not part of a capture
			preview_catalog::event_entry e; e.id = "x.1";
			loaded.country_events = {e};
			preview_campaign_capture capture;
			preview_campaign_copy_state(capture.catalog, loaded);
			capture.content_key = preview_campaign_content_key(loaded);
			capture.player = 1;
			capture.catalog.owners[2] = 1;
			capture.catalog.controllers[2] = 1;
			expect(capture.catalog.label_paths.empty() && loaded.label_paths.size() == 4 && capture.catalog.countries.size() == 3,
				"A campaign capture copied the kept content or moved it out of the catalog");
			expect(preview_campaign_validate(capture, loaded).empty(), "A good campaign capture was refused");
			auto other = capture; other.content_key ^= 1;
			auto unknown_owner = capture; unknown_owner.catalog.owners[1] = 7;
			auto bad_player = capture; bad_player.player = 9;
			auto bad_format = capture; bad_format.format = 99;
			auto renamed = capture; renamed.catalog.countries[2].tag = "CCC";
			auto fewer = capture; fewer.catalog.province_profiles.pop_back();
			auto bad_tick = capture; bad_tick.tick = 5;
			for(auto const* bad : {&other, &unknown_owner, &bad_player, &bad_format, &renamed, &fewer, &bad_tick})
				expect(!preview_campaign_validate(*bad, loaded).empty(), "A broken campaign capture was accepted");
			// The AI's lists travel with the copied state.
			{
				preview_catalog live = loaded; live.ai_lists.get<int>() = 41;
				preview_catalog copy; preview_campaign_copy_state(copy, live);
				expect(copy.ai_lists.find<int>() && *copy.ai_lists.find<int>() == 41 && live.label_paths.size() == 4, "The AI's lists were not copied with the campaign");
			}
			auto changed = loaded; changed.country_events[0].id = "x.2";
			expect(preview_campaign_content_key(changed) != preview_campaign_content_key(loaded), "The content key ignored the events");
		}
		// Gameplay defines through the mod overlay, and simulation behaviour that follows them.
		const DataFiles base_game(sim / "base");
		const DataFiles modded(sim / "base", {read_mounted_mod(sim / "mod" / "descriptor.mod", sim / "mod")});
		const DataFiles replaced(sim / "base", {read_mounted_mod(sim / "mod" / "descriptor.mod", sim / "mod"),
			read_mounted_mod(sim / "replace" / "descriptor.mod", sim / "replace")});
		const auto vanilla_defines = read_preview_defines(base_game), mod_defines = read_preview_defines(modded),
			replaced_defines = read_preview_defines(replaced), hard_defines = read_preview_defines(base_game, "hard");
		expect(vanilla_defines.get("NDiplomacy.INCREASE_TRUST_COST", -1) == 10 && vanilla_defines.get("NDiplomacy.FABRICATE_CLAIM_COST", -1) == 20 &&
			vanilla_defines.get("NDiplomacy.FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM", -1) == 0.25 &&
			vanilla_defines.get("NDiplomacy.AFTER_LIST", -1) == -7.5 && vanilla_defines.get("NGame.MAX_GOVERNMENT_REFORMS_PER_TIER", -1) == 16 &&
			vanilla_defines.get("NGame.START_DATE", -1) == -1 && vanilla_defines.get("NAI.AGGRESSIVENESS", -1) == 200,
			"Base defines.lua was not read by namespace");
		expect(hard_defines.get("NAI.AGGRESSIVENESS", -1) == 999, "A difficulty file did not apply for its difficulty");
		expect(mod_defines.get("NDiplomacy.INCREASE_TRUST_COST", -1) == 4 && mod_defines.get("NDiplomacy.INCREASE_TRUST_AMOUNT", -1) == 7 &&
			mod_defines.get("NAI.AGGRESSIVENESS", -1) == 450 && mod_defines.get("NAI.DIPLOMATIC_INTEREST_DISTANCE", -1) == 150,
			"A mod's common/defines override did not apply over the base game");
		expect(replaced_defines.get("NDiplomacy.INCREASE_TRUST_AMOUNT", -1) == 2 && replaced_defines.get("NDiplomacy.INCREASE_TRUST_COST", -1) == 10 &&
			replaced_defines.get("NAI.AGGRESSIVENESS", -1) == 200, "replace_path on common/defines did not drop the earlier layers' overrides");
		// Two allied AI countries of equal manpower: favours buy trust at INCREASE_TRUST_COST for INCREASE_TRUST_AMOUNT.
		const auto trust_after = [](preview_defines const& defines, int months) {
			preview_catalog catalog;
			catalog.defines = defines;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) {
				catalog.countries[c].owned = true;
				catalog.countries[c].military.manpower = 10.0;
				catalog.countries[c].allies = {3u - c};
			}
			for(int m = 0; m < months; ++m) preview_favors_month(catalog, 0);
			return int(preview_start_trust(catalog, 1, 2));
		};
		expect(trust_after(vanilla_defines, 36) == 50 && trust_after(vanilla_defines, 61) == 55, "Base trust purchase timing changed");
		expect(trust_after(mod_defines, 36) == 57, "Modded INCREASE_TRUST_COST/AMOUNT did not change the trust bought");
		// The fabricate-claim cost follows FABRICATE_CLAIM_COST.
		const auto claim_cost = [](preview_defines const& defines) {
			preview_catalog catalog;
			catalog.defines = defines;
			catalog.countries.resize(3);
			return preview_fabricate_cost(catalog, 1, 2);
		};
		expect(claim_cost(vanilla_defines) == 20 && claim_cost(mod_defines) == 33, "Modded FABRICATE_CLAIM_COST did not change the claim cost");
		// Offensive calls (FUN_140395c70): -1000 below CALL_TO_ARMS_COST favours with the caller, -1000 within
		// OFFENSIVE_WAR_COOLDOWN years of the last one; defensive calls are not affected.
		{
			const auto call = [](preview_defines const& defines, int favors, int last_call, bool defensive) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(4);
				for(auto& k : catalog.countries) k.owned = true;
				catalog.today = preview_day(4000);
				catalog.countries[2].favor_relations.push_back({1u, favors, 0, last_call});
				return preview_call_to_arms_score(catalog, 2, 1, {3u}, defensive);
			};
			const int paid = call(vanilla_defines, 10000, INT_MIN, false), unpaid = call(vanilla_defines, 9999, INT_MIN, false);
			const int recent = call(vanilla_defines, 10000, 4000 - 365 * 9, false), old = call(vanilla_defines, 10000, 4000 - 365 * 11, false);
			expect(paid - unpaid == 1000 && paid - recent == 1000 && old == paid && call(vanilla_defines, 0, 3999, true) == call(vanilla_defines, 10000, INT_MIN, true),
				"Offensive calls do not need CALL_TO_ARMS_COST favours or do not wait OFFENSIVE_WAR_COOLDOWN years");
			expect(call(mod_defines, 10000, INT_MIN, false) - call(mod_defines, 25000, INT_MIN, false) == -1000, "A modded CALL_TO_ARMS_COST is ignored");
		}
		// An AI stack with no enemy over land sends across the sea a detachment of as many regiments as its country's free
		// transports carry, and keeps the rest (the unit type's `type = transport` from common/units).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(auto& k : catalog.countries) k.owned = true;
			catalog.owners = {0, 1, 0, 2};
			catalog.controllers = catalog.owners;
			catalog.province_profiles.resize(4);
			for(uint16_t p = 1; p < 4; ++p) catalog.province_profiles[p].original_id = p;
			catalog.neighbors = {{}, {2}, {1, 3}, {2}};
			catalog.impassable = {0, 0, 0, 0};
			catalog.water_province = {0, 0, 1, 0};
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "infantry";
			catalog.unit_types[1].kind = "transport";
			catalog.wars.resize(1);
			catalog.wars[0].attackers = {1};
			catalog.wars[0].defenders = {2};
			preview_army stack;
			stack.owner = 1;
			stack.location = 1;
			stack.units.resize(5);
			for(auto& r : stack.units) { r.type = 0; r.strength = 1.0f; }
			preview_army fleet;
			fleet.owner = 1;
			fleet.location = 2;
			fleet.navy = true;
			fleet.units.resize(2);
			for(auto& r : fleet.units) { r.type = 1; r.strength = 1.0f; }
			catalog.armies = {stack, fleet};
			preview_advance_ai(catalog, 0, glm::vec2(100.f, 100.f));
			const bool split = catalog.armies.size() == 3 && catalog.armies[0].units.size() == 3 && catalog.armies[2].units.size() == 2 &&
				!catalog.armies[2].path.empty() && catalog.armies[2].path.back() == 3;
			preview_advance_ai(catalog, 0, glm::vec2(100.f, 100.f));
			expect(split && catalog.armies.size() == 3, "An AI stack does not send its transports' worth of regiments across the sea, or sends more");
		}
		// A naval battle's end tells the human NAVALBATTLEOVER with ship counts, captures, the winner's adjective and the enemy.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(auto& k : catalog.countries) k.owned = true;
			catalog.countries[1].adjective = L"Alandic";
			catalog.countries[2].name = L"Bland";
			catalog.player = 1;
			catalog.names = {L"", L"Sea"};
			catalog.owners = {0, 0};
			catalog.neighbors = {{}, {}};
			catalog.water_province = {0, 1};
			catalog.wars.resize(1);
			catalog.wars[0].attackers = {1};
			catalog.wars[0].defenders = {2};
			preview_unit_type ship;
			ship.key = "synthetic_heavy";
			ship.kind = "heavy_ship";
			catalog.unit_types.push_back(ship);
			preview_army ours, theirs;
			ours.owner = 1; ours.location = 1; ours.navy = true;
			ours.units = {{0, 1.f, 3.f}, {0, 1.f, 3.f}};
			theirs.owner = 2; theirs.location = 1; theirs.navy = true;
			theirs.units = {{0, .1f, 0.f}, {0, .9f, 0.f}};
			catalog.armies = {ours, theirs};
			catalog.message_types["NAVALBATTLEOVER"] = {true, true, "cat_combat", "combat"};
			catalog.event_texts["NAVALBATTLEOVER_LOG"] = L"We $RESULT$ the $NAME$.";
			catalog.event_texts["NAVALBATTLEOVER_1"] = L"$NAME$";
			catalog.event_texts["RESULT_WON"] = L"won";
			preview_catalog::battle b;
			b.province = 1;
			b.naval = true;
			b.attacker.armies = {0};
			b.defender.armies = {1};
			std::mt19937 dice(3);
			const auto rules = preview_military_sim_rules::from(catalog.defines);
			preview_naval_battle_day(catalog, b, dice, rules, 5, 5);
			const auto token = [&](std::wstring_view key) {
				if(catalog.message_popups.empty()) return std::wstring{L"-"};
				for(auto const& [k, v] : catalog.message_popups[0].tokens) if(k == key) return v;
				return std::wstring{L"-"};
			};
			expect(b.over && catalog.message_log.size() == 1 && catalog.message_log[0].text == L"We won the Naval Battle of Sea." &&
				token(L"$WINNER$") == L"Alandic" && token(L"$OTHER$") == L"Bland" && token(L"$SHIPS$") != L"-" && token(L"$CAPTURE$") != L"-" &&
				catalog.message_popups[0].other == 2, "NAVALBATTLEOVER lacks its ship counts, captures, winner or enemy");
		}
		// A subject declares only on whom its subject type's can_fight lists (common/subject_types).
		{
			preview_catalog catalog;
			catalog.countries.resize(6);
			for(auto& k : catalog.countries) k.owned = true;
			catalog.today = preview_day(400);
			for(unsigned c : {2u, 3u}) { catalog.countries[c].overlord = 1; catalog.countries[c].subject_type = "daimyo_vassal"; }
			catalog.countries[4].overlord = 1; catalog.countries[4].subject_type = "vassal";
			catalog.subject_relations_allowed["daimyo_vassal"].fight.same = {"daimyo_vassal"};
			catalog.subject_relations_allowed["vassal"];
			catalog.subject_relations_allowed["tributary_state"].fight.independent = true;
			const bool daimyos = preview_ai_can_declare(catalog, 2, 3), daimyo_out = preview_ai_can_declare(catalog, 2, 5);
			const bool vassal = preview_ai_can_declare(catalog, 4, 5), vassal_daimyo = preview_ai_can_declare(catalog, 4, 2);
			catalog.countries[4].subject_type = "tributary_state";
			const bool tributary = preview_ai_can_declare(catalog, 4, 5);
			expect(daimyos && !daimyo_out && !vassal && !vassal_daimyo && tributary, "A subject's declarations do not follow its subject type's can_fight");
		}
		// The call score's attitude and aggressive expansion terms (FUN_140395c70, DIPLO_ATTITUDE and DIPLO_WANT_WAR): a rival
		// enemy +40 (halved, with two enemies, unless it leads), - AE opinion / 5, and an offensive call costs 30 unless the
		// called country's attitude towards the caller has +0x30 (allied).
		{
			const auto call = [](bool defensive, auto&& setup) {
				preview_catalog catalog;
				catalog.countries.resize(5);
				for(auto& k : catalog.countries) k.owned = true;
				catalog.today = preview_day(4000);
				catalog.countries[2].favor_relations.push_back({1u, 100000, 0, INT_MIN});
				setup(catalog);
				return preview_call_to_arms_score(catalog, 2, 1, {3u, 4u}, defensive);
			};
			const auto none = [](preview_catalog&) {};
			const int base = call(true, none);
			const int rival_leader = call(true, [](preview_catalog& c) { c.countries[2].rivals.push_back({3u, 0}); });
			const int rival_other = call(true, [](preview_catalog& c) { c.countries[2].rivals.push_back({4u, 0}); });
			const int ae = call(true, [](preview_catalog& c) { c.countries[2].opinions.push_back({3u, "aggressive_expansion", -23.0}); });
			const int allied_offence = call(false, [](preview_catalog& c) { c.countries[2].allies = {1u}; c.countries[1].allies = {2u}; });
			expect(rival_leader - base == 40 && rival_other - base == 20 && ae - base == 4 && allied_offence - call(false, none) == 30,
				"The call score's attitude or aggressive expansion terms changed (expected +40, +20, +4 and +30)");
		}
		// Spy networks (eu4_preview_spy_networks.hpp): a month's growth is BUILD_SPY_NETWORK_SPEED x (1 + RIVAL_SPY_OFFENCE
		// for a rival) in hundredths, a network nobody builds loses SPY_NETWORK_DECAY, and a claim needs the network to hold
		// the cost, which it then pays.
		{
			const auto spy_catalog = [](preview_defines const& defines, bool rival) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				for(auto& k : catalog.countries) k.owned = true;
				if(rival) catalog.countries[1].rivals = {{2u, 0}};
				preview_spy_start(catalog, 1, 2);
				preview_spy_networks_month(catalog);
				return catalog;
			};
			auto plain = spy_catalog(vanilla_defines, false);
			auto rival = spy_catalog(vanilla_defines, true);
			auto modded_spy = spy_catalog(mod_defines, false);
			expect(preview_spy_network(plain.countries[1], 2) == 150 && preview_spy_network(rival.countries[1], 2) == 188 && preview_spy_network(modded_spy.countries[1], 2) == 300,
				"A spy network does not grow by BUILD_SPY_NETWORK_SPEED (x 1.25 for a rival) a month, or a modded speed is ignored");
			rival.countries[1].spying.clear();
			preview_spy_networks_month(rival);
			expect(preview_spy_network(rival.countries[1], 2) == 88, "A spy network nobody builds does not lose SPY_NETWORK_DECAY a month");
			plain.owners = {0, 2};
			plain.province_profiles.resize(2);
			plain.countries[1].spy_networks = {{2u, 1999}};
			const bool short_network = preview_fabricate_affordable(plain, 1, 1);
			plain.countries[1].spy_networks = {{2u, 2000}};
			const bool enough = preview_fabricate_affordable(plain, 1, 1);
			preview_ai_fabricate_send(plain, 1, 1);
			expect(!short_network && enough && preview_spy_network(plain.countries[1], 2) == 0 &&
				std::ranges::find(plain.province_profiles[1].claim_countries, 1u) != plain.province_profiles[1].claim_countries.end(),
				"Fabricating a claim does not need and spend FABRICATE_CLAIM_COST of spy network, or the claim is not made at once");
		}
		// Lucky nations from common/historial_lucky.txt (base game, then a mod's replacement file): file order, triggers,
		// the player skipped, the cap of eight.
		const auto lucky_after = [](DataFiles const& files, unsigned player, int year) {
			preview_catalog catalog;
			catalog.countries.resize(5);
			char const* tags[] = {"", "AAA", "BBB", "CCC", "DDD"};
			for(unsigned c = 1; c < 5; ++c) { catalog.countries[c].tag = tags[c]; catalog.countries[c].owned = true; }
			catalog.countries[3].owned = false; // CCC does not exist
			catalog.luck_modifiers = {{"global_unrest", -1.0}};
			catalog.start_year = year;
			catalog.player = player;
			const auto path = files.resolve("common/historial_lucky.txt");
			std::ifstream in(path, std::ios::binary);
			catalog.lucky_doc = mercator::eu4::script::parse(std::string(std::istreambuf_iterator<char>(in), {}));
			for(auto n = catalog.lucky_doc.nodes[0].first_child; n; n = catalog.lucky_doc.nodes[n].next_sibling)
				catalog.lucky_candidates.emplace_back(catalog.lucky_doc.nodes[n].key, n);
			preview_choose_lucky_nations(catalog);
			std::string out;
			for(unsigned c = 1; c < 5; ++c) if(catalog.countries[c].lucky) {
				out += catalog.countries[c].tag;
				expect(catalog.countries[c].start_modifiers["global_unrest"] == -1.0, "A lucky nation lacks the luck modifier");
			}
			return out;
		};
		expect(lucky_after(base_game, 0, 1444) == "AAABBBDDD", "Base historical lucky nations");
		expect(lucky_after(base_game, 1, 1444) == "BBBDDD", "The player must not be a lucky nation");
		expect(lucky_after(modded, 0, 1444) == "DDD", "A mod's historial_lucky.txt did not replace the base list");
		{
			// The AI's debate choice (FUN_1400a7710): offered issues whose allow holds, scored by ai_will_do plus a random
			// whole number below it; the best above zero is debated, and none starts while a debate is under way.
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].tag = "AAA";
			catalog.countries[1].reform_keys = {"parl_reform"};
			catalog.reform_data_by_key["parl_reform"].attributes = {"has_parliament"};
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"issue_a = { ai_will_do = { factor = 0 } }"
				" issue_b = { ai_will_do = { factor = 1 modifier = { factor = 5 tag = AAA } } }"
				" issue_c = { allow = { tag = BBB } ai_will_do = { factor = 1000 } }"));
			catalog.event_documents.push_back(doc);
			for(auto n = doc->nodes[0].first_child; n; n = doc->nodes[n].next_sibling) {
				preview_catalog::parliament_issue issue;
				issue.key = doc->nodes[n].key;
				for(auto f = doc->nodes[n].first_child; f; f = doc->nodes[f].next_sibling) {
					if(doc->nodes[f].key == "allow") issue.allow = f;
					if(doc->nodes[f].key == "ai_will_do") issue.ai_will_do = f;
				}
				catalog.parliament_issues.push_back(std::move(issue));
			}
			catalog.parliaments[1].offered = {"issue_a", "issue_b", "issue_c"};
			std::mt19937 dice{7};
			expect(preview_parliament_ai_day(catalog, 1, dice) && catalog.parliaments[1].issue == "issue_b",
				"The AI did not debate the offered issue with the best ai_will_do whose allow holds");
			expect(catalog.parliaments[1].offered.size() == 3, "A debate's start cleared the offered issues (FUN_140963f10 keeps them)");
			expect(!preview_parliament_ai_day(catalog, 1, dice) && catalog.parliaments[1].issue == "issue_b",
				"The AI started a debate while one was under way");
			// Seats (FUN_140962440 / FUN_140962540): below the target the AI seats its best-weighted core in a state, the
			// capital (x10) here, and the new seat rolls into the debate under way.
			catalog.owners.assign(4, 1);
			catalog.owners[0] = 0;
			catalog.province_profiles.resize(4);
			catalog.countries[1].capital = 2;
			for(uint16_t p = 1; p < 4; ++p) {
				auto& prof = catalog.province_profiles[p];
				prof.core_countries = {1};
				prof.area_key = "area_x";
				prof.development = {3, 3, 3};
			}
			catalog.states["area_x|1"] = true;
			expect(preview_parliament_seat_target(catalog, 1) == 1, "Seat target is not max(1, home cores / 5)");
			catalog.parliament_issues[1].backing_percentage = 100;
			preview_parliament_ai_day(catalog, 1, dice);
			expect(catalog.province_profiles[2].parliament && !catalog.province_profiles[1].parliament &&
				catalog.parliaments[1].backing.size() == 1 && catalog.parliaments[1].backing[0] == std::pair<uint16_t, bool>{2, true},
				"The AI did not seat its capital, or the new seat did not join the debate");
			preview_parliament_ai_day(catalog, 1, dice);
			expect(preview_parliament_seats(catalog, 1).size() == 1, "The AI added a seat beyond its target");
			// Bribes: only at a 0% chance to win, rarely (100 x seats in 10000 a day over the years left); the seat then backs.
			auto bribe_doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse("b = { ai_will_do = { factor = 1 } }"));
			catalog.event_documents.push_back(bribe_doc);
			preview_catalog::parliament_bribe bribe;
			bribe.key = "b";
			bribe.document = uint32_t(catalog.event_documents.size() - 1);
			bribe.ai_will_do = bribe_doc->nodes[bribe_doc->nodes[0].first_child].first_child;
			catalog.parliament_bribes = {bribe};
			catalog.parliaments[1].backing[0].second = false;
			catalog.parliaments[1].bribes = {0};
			bool bribed = false;
			for(int day = 0; day < 20000 && !bribed; ++day) bribed = preview_parliament_ai_bribe(catalog, 1, dice);
			// The only seat now backs: a 100% chance to win resolves the debate at once (FUN_1402a4250 -> FUN_140963020).
			expect(bribed && catalog.parliaments[1].issue.empty() && catalog.parliaments[1].last_result == 1 &&
				!preview_parliament_ai_bribe(catalog, 1, dice),
				"A bribe to a 100% chance to win did not pass the issue at once, or the AI bribed with no debate");
			// Scripted functions (common/scripted_functions, FUN_140acd150): a condition fails only when its potential holds
			// and its allow does not; province functions see ROOT = the province. A mod forbidding new seats stops the AI.
			auto functions = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"can_add_seat_in_parliament = { condition = { tooltip = NO_SEAT potential = { owner = { tag = AAA } } allow = { always = no } } }\n"
				"can_reduce_war_exhaustion = { condition = { potential = { tag = BBB } allow = { always = no } } }\n"
				"can_change_national_focus = { condition = { allow = { always = no } } }\n"
				"can_improve_tax = { condition = { allow = { always = no } } }"));
			catalog.event_documents.push_back(functions);
			const auto fdoc = uint32_t(catalog.event_documents.size() - 1);
			for(auto top = functions->nodes[0].first_child; top; top = functions->nodes[top].next_sibling) {
				preview_catalog::scripted_function function{fdoc, {}};
				const auto cond = functions->nodes[top].first_child;
				preview_catalog::scripted_function_condition condition;
				for(auto f = functions->nodes[cond].first_child; f; f = functions->nodes[f].next_sibling) {
					if(functions->nodes[f].key == "potential") condition.potential = f;
					else if(functions->nodes[f].key == "allow") condition.allow = f;
					else if(functions->nodes[f].key == "tooltip") condition.tooltip = functions->nodes[f].value;
				}
				function.conditions.push_back(condition);
				catalog.scripted_functions[functions->nodes[top].key] = function;
			}
			std::string const* failed = nullptr;
			expect(!preview_scripted_function_province(catalog, "can_add_seat_in_parliament", 1, 1, &failed) && failed && *failed == "NO_SEAT",
				"A failing scripted function condition passed, or lost its tooltip");
			expect(preview_scripted_function(catalog, "can_reduce_war_exhaustion", preview_trigger_scope{&catalog, 1, 1444}) &&
				preview_scripted_function(catalog, "can_make_core", preview_trigger_scope{&catalog, 1, 1444}),
				"A scripted function failed with its potential false, or a missing one failed");
			catalog.province_profiles[2].parliament = false;
			catalog.parliaments[1].backing.clear();
			catalog.parliaments[1].bribes.clear();
			preview_parliament_ai_day(catalog, 1, dice);
			expect(preview_parliament_seats(catalog, 1).empty(), "The AI added a seat that can_add_seat_in_parliament forbids");
			catalog.countries[1].military.focus = -1;
			catalog.countries[1].military.power = {999.0, 999.0, 999.0};
			expect(!preview_set_focus(catalog, catalog.countries[1], 1) && !preview_buy_development(catalog, 1, 1, 0),
				"A focus change or a tax purchase went through although its scripted function forbids it");
			catalog.scripted_functions.erase("can_change_national_focus");
			expect(preview_set_focus(catalog, catalog.countries[1], 1), "A focus change failed without its scripted function");
			// Age absolutism actions (FUN_14008cd10 / FUN_1402a0a20): the age's change, scaled by development / 20 for a
			// province action, within 0 and max_absolutism.
			catalog.age_defs.resize(1);
			catalog.age_defs[0].absolutism_actions = {{"stability", 1000}, {"manual_seat_in_parliament", -2000}};
			catalog.current_age_index = 1;
			catalog.countries[1].start_modifiers["max_absolutism"] = 100.0;
			catalog.countries[1].absolutism = 10.0;
			preview_absolutism_action(catalog, 1, "stability");
			preview_absolutism_action(catalog, 1, "manual_seat_in_parliament", 2); // development 9: -2 x 9 / 20 = -0.9
			preview_absolutism_action(catalog, 1, "harsh_treatment");
			catalog.age_defs[0].absolutism_actions.emplace_back("debase_currency", -1000);
			preview_absolutism_action(catalog, 1, "debase_currency", 0, 3000); // three charges: -3
			preview_absolutism_action(catalog, 1, "stability", 0, 3000); // +3
			expect(std::abs(catalog.countries[1].absolutism - 10.1) < 1e-9, "Age absolutism actions not applied as eu4.exe does");
			// Automatic seats (FUN_14037a6a0): the capital at once, and none beyond the target (max(1, 3 / 5) = 1).
			for(uint16_t p = 1; p < 4; ++p) catalog.province_profiles[p].parliament = false;
			catalog.parliaments[1].issue.clear();
			preview_parliament_automatic_seats(catalog, dice);
			expect(catalog.province_profiles[2].parliament && preview_parliament_seats(catalog, 1).size() == 1,
				"The capital did not get its automatic seat");
			for(int month = 0; month < 120; ++month) preview_parliament_automatic_seats(catalog, dice);
			expect(preview_parliament_seats(catalog, 1).size() == 1, "Automatic seats went past the target");
			// Offered issues (FUN_140965d80): up to num_of_parliament_issues of the allowed ones (no `chance` block here, so
			// each weighs 1; issue_c's allow fails); the issue in effect is skipped.
			catalog.countries[1].start_modifiers["num_of_parliament_issues"] = 3;
			catalog.parliaments[1].offered.clear();
			catalog.parliaments[1].enacted.clear();
			preview_parliament_offer(catalog, 1, dice);
			expect(catalog.parliaments[1].offered.size() == 2 && std::ranges::find(catalog.parliaments[1].offered, "issue_c") == catalog.parliaments[1].offered.end(),
				"Offered issues not chosen as eu4.exe does");
			catalog.parliaments[1].offered.clear();
			catalog.parliaments[1].enacted = "issue_b";
			catalog.parliaments[1].enacted_until = int(catalog.today) + 365;
			preview_parliament_offer(catalog, 1, dice);
			expect(catalog.parliaments[1].offered == std::vector<std::string>{"issue_a"}, "The issue in effect was offered again");
			catalog.current_age_index = 0;
			catalog.reform_data_by_key["parl_reform"].attributes.clear();
			catalog.parliaments.clear();
			expect(!preview_parliament_ai_due(catalog, 1), "The AI considered a debate without a parliament");
		}
		// Casus belli triggers: core_claim needs a core, claim a claim (cb_core / cb_conquest).
		{
			// Disasters (eu4_preview_disasters.hpp, FUN_1403e0c30): a synthetic disaster rises by its holding progress
			// modifiers (thousandths), starts at 100 (its modifier and on_start event), runs on_monthly, ends with on_end
			// once can_end holds; another with down_progress falls when can_stop holds; triggers and effects see them.
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].tag = "AAA";
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"test_disaster = { potential = { tag = AAA } can_start = { tag = AAA } can_stop = { has_country_flag = stop_it }"
				" progress = { modifier = { factor = 30 tag = AAA } modifier = { factor = 25 tag = AAA } modifier = { factor = 100 tag = BBB } }"
				" can_end = { has_country_flag = end_it } modifier = { global_tax_modifier = -0.2 } on_start = test.1 on_end = test.2 }"
				" slow_disaster = { potential = { tag = AAA } can_start = { tag = AAA } can_stop = { has_country_flag = stop_it }"
				" progress = { modifier = { factor = 1 tag = AAA } } down_progress = { factor = 2 } }"
				" e1 = { has_disaster = test_disaster } e2 = { has_any_disaster = yes }"
				" e3 = { has_disaster_progress = { disaster = slow_disaster value = 3 } }"
				" x1 = { add_disaster_progress = { disaster = slow_disaster value = 10 } } x2 = { end_disaster = test_disaster }"));
			catalog.event_documents.push_back(doc);
			for(auto d = doc->nodes[0].first_child; d; d = doc->nodes[d].next_sibling) {
				if(!doc->nodes[d].key.ends_with("_disaster")) continue;
				preview_catalog::disaster_entry entry{doc->nodes[d].key, 0};
				preview_read_disaster(*doc, d, entry);
				catalog.disasters.push_back(std::move(entry));
			}
			expect(catalog.disasters.size() == 2 && catalog.disasters[0].progress.size() == 3 && catalog.disasters[0].progress[0].first == 30000 &&
				catalog.disasters[0].reset_on_stop && !catalog.disasters[1].reset_on_stop && catalog.disasters[1].down_base == 2000, "Disaster blocks were not read");
			auto& c = catalog.countries[1];
			const auto block = [&](char const* key) { for(auto n = doc->nodes[0].first_child; n; n = doc->nodes[n].next_sibling) if(doc->nodes[n].key == key) return n; return 0u; };
			const preview_trigger_scope scope{&catalog, 1, 1444, 0, 1};
			preview_disasters_month(catalog, nullptr);
			expect(c.disaster_progress[0] == 55000 && c.disaster_moving[0] == 1 && c.disaster_progress[1] == 1000, "Disaster progress did not add its holding modifiers");
			expect(preview_looming_disasters(catalog, 1) == std::vector<std::pair<size_t, int>>{{0, 55000}, {1, 1000}}, "alert_incoming_disaster's list");
			catalog.alert_categories[14] = 0;
			{ const auto list = preview_player_alerts(catalog, 1, 1444, 0); expect(std::ranges::find(list, 14u) != list.end(), "A rising disaster did not raise alert_incoming_disaster"); }
			preview_disasters_month(catalog, nullptr);
			expect(preview_disaster_running(c, 0) && c.disaster_progress[0] == 0, "A disaster at 100 did not start");
			expect(std::abs(c.start_modifiers["global_tax_modifier"] + 0.2) < 1e-9, "A running disaster's modifier is not applied");
			expect(std::ranges::any_of(catalog.pending_events, [](auto const& e) { return e.id == "test.1"; }) || std::ranges::any_of(catalog.ai_events, [](auto const& e) { return e.id == "test.1"; }),
				"A starting disaster did not fire its on_start event");
			expect(preview_eval_trigger(*doc, block("e1"), scope) == true && preview_eval_trigger(*doc, block("e2"), scope) == true, "has_disaster / has_any_disaster");
			expect(preview_eval_trigger(*doc, block("e3"), scope) == false, "has_disaster_progress below the value");
			preview_effect_context ctx{&catalog, 1};
			preview_run_effects(*doc, block("x1"), ctx);
			expect(c.disaster_progress[1] == 12000 && preview_eval_trigger(*doc, block("e3"), scope) == true, "add_disaster_progress");
			c.flags.push_back("end_it");
			preview_disasters_month(catalog, nullptr);
			expect(!preview_disaster_running(c, 0) && std::abs(c.start_modifiers["global_tax_modifier"]) < 1e-9, "A disaster whose can_end holds did not end");
			expect(std::ranges::any_of(catalog.ai_events, [](auto const& e) { return e.id == "test.2"; }), "An ending disaster did not fire its on_end event");
			c.flags.push_back("stop_it");
			const int before = c.disaster_progress[1];
			preview_disasters_month(catalog, nullptr);
			expect(c.disaster_progress[1] == before - 2000, "down_progress did not lower the progress while can_stop holds");
			expect(c.disaster_progress[0] == 0 && c.disaster_moving[0] == 0, "Without down_progress, can_stop did not reset the progress");
			c.flags.clear();
			c.active_disasters.push_back(0);
			preview_run_effects(*doc, block("x2"), ctx);
			expect(c.active_disasters.empty(), "end_disaster");
			// A country without disaster slots (a save that has none) gains none from add_disaster_progress (Harbor #405).
			catalog.countries.resize(3);
			catalog.countries[2].owned = 1;
			preview_effect_context other{&catalog, 2};
			preview_run_effects(*doc, block("x1"), other);
			expect(catalog.countries[2].disaster_progress.empty(), "add_disaster_progress created a country's disaster slots");
			// A restored record with progress but no moving flags (Harbor #447): the month sizes each list on its own.
			catalog.countries[2].disaster_progress.assign(catalog.disasters.size(), 0);
			preview_disasters_month(catalog, nullptr);
			expect(catalog.countries[2].disaster_moving.size() == catalog.disasters.size(), "A progress-only disaster record was not given its moving flags");
		}
		{
			// Ruler and heir flags keep the day they were set; clearing one drops its day; a new heir starts afresh.
			preview_catalog catalog;
			catalog.countries.resize(2);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.heir = L"Heir";
			c.heir_birth = -1000;
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"a = { set_ruler_flag = r1 set_heir_flag = h1 } b = { set_ruler_flag = r2 clr_ruler_flag = r1 set_ruler_flag = r2 }"));
			catalog.today = 10;
			preview_effect_context ctx{&catalog, 1, 10};
			preview_run_effects(*doc, doc->nodes[0].first_child, ctx);
			catalog.today = 25;
			preview_effect_context later{&catalog, 1, 25};
			preview_run_effects(*doc, doc->nodes[doc->nodes[0].first_child].next_sibling, later);
			expect(c.ruler_flags == std::vector<std::string>{"r2"} && c.ruler_flag_days == std::vector<int>{25} &&
				c.heir_flags == std::vector<std::string>{"h1"} && c.heir_flag_days == std::vector<int>{10},
				"Ruler and heir flags did not keep the days they were set");
			auto t = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"x = { had_ruler_flag = { flag = r2 days = 5 } } y = { had_heir_flag = { flag = h1 days = 20 } } z = { had_ruler_flag = { flag = r2 days = 6 } }"));
			const preview_trigger_scope scope{&catalog, 1, 1444, 0, 1};
			catalog.today = 30;
			const auto x = t->nodes[0].first_child, y = t->nodes[x].next_sibling, z = t->nodes[y].next_sibling;
			expect(preview_eval_trigger(*t, x, scope) == true && preview_eval_trigger(*t, y, scope) == true && preview_eval_trigger(*t, z, scope) == false,
				"had_ruler_flag / had_heir_flag did not read the flags' days");
		}
		{
			// A country without an infantry type raises its whole start army as cavalry (FUN_1403771b0; Anbennar's centaurs).
			preview_catalog catalog;
			catalog.countries.resize(2);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.capital = 1;
			c.economy.known = true;
			c.economy.land_force_limit = 4;
			c.unit_keys[1] = "cav";
			catalog.unit_types.push_back({"cav", "cavalry"});
			catalog.owners = {0, 1};
			catalog.province_profiles.resize(2);
			generate_preview_armies(catalog);
			expect(catalog.armies.size() == 1 && catalog.armies[0].units.size() == 3 &&
				std::ranges::all_of(catalog.armies[0].units, [](auto const& u) { return u.type == 0; }),
				"A country without infantry did not raise its start army as cavalry");
		}
		{
			// capital_scope = { PREV = { cavalry = PREV } } (Anbennar's centaur.3): the country's cavalry in its capital.
			preview_catalog catalog;
			catalog.countries.resize(2);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.capital = 1;
			c.unit_keys = {"inf", "cav", "art"};
			catalog.unit_types.push_back({"cav", "cavalry"});
			catalog.owners = {0, 1};
			catalog.controllers = {0, 1};
			catalog.province_profiles.resize(2);
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse("x = { capital_scope = { PREV = { cavalry = PREV cavalry = PREV } } }"));
			preview_effect_context ctx{&catalog, 1};
			preview_run_effects(*doc, doc->nodes[0].first_child, ctx);
			expect(catalog.armies.size() == 1 && catalog.armies[0].owner == 1 && catalog.armies[0].location == 1 && catalog.armies[0].units.size() == 2 && ctx.unhandled == 0,
				"capital_scope = { PREV = { cavalry = PREV } } did not raise the country's cavalry in its capital");
			auto kill = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"x = { capital_scope = { kill_units = { who = PREV type = cavalry amount = 1 } } }"
				" y = { capital_scope = { kill_units = { who = PREV type = infantry amount = 5 } kill_units = { who = PREV type = cav amount = 9 } } }"));
			const auto kx = kill->nodes[0].first_child;
			preview_run_effects(*kill, kx, ctx);
			expect(catalog.armies[0].units.size() == 1 && ctx.unhandled == 0, "kill_units did not remove one cavalry regiment");
			preview_run_effects(*kill, kill->nodes[kx].next_sibling, ctx);
			expect(catalog.armies[0].units.empty() && ctx.unhandled == 0, "kill_units by unit key did not remove the rest");
			{
				catalog.countries[1].tag = "AAA";
				catalog.tag_index["AAA"] = 1;
				catalog.countries[1].military.manpower = 8000;
				catalog.countries[1].military.sailors = 2000;
				catalog.province_profiles[1].original_id = 77;
				auto setup = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
					"x = { AAA = { capital_scope = { kill_units = { who = PREV type = cavalry amount = 3 } } 77 = { kill_units = { who = PREV type = cavalry amount = 9 } }"
					" add_manpower = -10 add_sailors = -1000 } }"));
				preview_effect_context sctx{&catalog, 1};
				preview_run_effects(*setup, setup->nodes[0].first_child, sctx);
				expect(catalog.countries[1].military.manpower == 0 && catalog.countries[1].military.sailors == 1000 && sctx.unhandled == 0,
					"Anbennar's setup block (kill_units, add_manpower, add_sailors after province scopes) did not apply");
			}
			// export_to_variable liberty_desire (Harbor #467): a subject's value, 0 for a country that is no subject.
			catalog.countries.resize(3);
			catalog.countries[2].owned = 1;
			catalog.countries[2].overlord = 1;
			catalog.countries[2].liberty_desire = 37.5;
			catalog.tag_index["AAA"] = 1;
			catalog.tag_index["BBB"] = 2;
			catalog.countries[1].tag = "AAA";
			catalog.countries[2].tag = "BBB";
			auto ex = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"x = { export_to_variable = { which = ld value = trigger_value:liberty_desire who = BBB } export_to_variable = { which = own value = trigger_value:liberty_desire } }"));
			preview_effect_context ectx{&catalog, 1};
			preview_run_effects(*ex, ex->nodes[0].first_child, ectx);
			auto const& vars = catalog.countries[1].variables;
			expect(ectx.unhandled == 0 && vars.contains("ld") && vars.contains("own") && vars.at("ld") == preview_script_fixed(37.5) && vars.at("own") == preview_script_fixed(0),
				"export_to_variable did not export liberty desire");
		}
		{
			// EU4 reads logical operators in any case (flavor_geo.1's `not = { ... }`, which original EU4 fires on_startup).
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].tag = "GEO";
			const auto doc = mercator::eu4::script::parse("a = { not = { tag = AAA } } b = { or = { tag = AAA tag = GEO } } c = { and = { tag = GEO not = { tag = GEO } } }");
			const auto block = [&](char const* key) { for(auto n = doc.nodes[0].first_child; n; n = doc.nodes[n].next_sibling) if(doc.nodes[n].key == key) return n; return 0u; };
			const preview_trigger_scope scope{&catalog, 1, 1444, 0, 1};
			expect(preview_eval_trigger(doc, block("a"), scope) == true && preview_eval_trigger(doc, block("b"), scope) == true &&
				preview_eval_trigger(doc, block("c"), scope) == false, "Lower-case not / or / and");
		}
		{
			// Event auto-select (FUN_140756f00 / FUN_1410bbeb0 / FUN_1410ba1a0): a player's event unanswered past its firing
			// date + NGui.AUTO_SELECT_EVENT_MONTHS (4) takes its first option whose trigger holds; a hidden event never waits.
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].tag = "AAA";
			catalog.player = 1;
			catalog.start_days = 1444 * 365 + 304 + 10; // 1444.11.11
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"country_event = { id = t.1 is_triggered_only = yes option = { trigger = { tag = BBB } set_country_flag = first }"
				" option = { set_country_flag = second } option = { set_country_flag = third } }"
				" country_event = { id = t.2 hidden = yes is_triggered_only = yes option = { set_country_flag = hidden_ran } }"));
			catalog.event_documents.push_back(doc);
			for(auto n = doc->nodes[0].first_child; n; n = doc->nodes[n].next_sibling) {
				preview_catalog::event_entry e{{}, 0, n};
				for(auto f = doc->nodes[n].first_child; f; f = doc->nodes[f].next_sibling) {
					if(doc->nodes[f].key == "id") e.id = doc->nodes[f].value;
					if(doc->nodes[f].key == "hidden") e.hidden = doc->nodes[f].value == "yes";
				}
				e.triggered_only = true;
				catalog.country_events.push_back(e);
			}
			preview_queue_event(catalog, 1, "t.1", 0, 0, 0);
			preview_queue_event(catalog, 1, "t.2", 0, 0, 0);
			expect(catalog.pending_events.size() == 1 && catalog.ai_events.size() == 1, "A hidden event waited for the player");
			const int deadline = preview_add_months(catalog, 0, 4); // 1445.3.11
			catalog.today = preview_day(deadline);
			expect(preview_auto_select_events(catalog, 1445) == 0 && catalog.pending_events.size() == 1, "An event was auto-selected on its deadline");
			catalog.today = preview_day(deadline + 1);
			expect(preview_auto_select_events(catalog, 1445) == 1 && catalog.pending_events.empty(), "An expired event was not auto-selected");
			auto const& flags = catalog.countries[1].flags;
			expect(std::ranges::find(flags, "second") != flags.end() && std::ranges::find(flags, "first") == flags.end(),
				"Auto-select did not take the first option whose trigger holds");
		}
		{
			// A fire_only_once on_startup event with a trigger any country meets (Anbennar's centaur.3, Harbor #440): REB, first
			// in eu4.exe's startup list though it owns nothing, takes it; the human player after it does not get it.
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].tag = "REB";
			catalog.countries[2].tag = "AAA";
			catalog.countries[2].owned = 1;
			catalog.player = 2;
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"country_event = { id = s.1 fire_only_once = yes is_triggered_only = yes trigger = { always = yes } option = { AAA = { set_country_flag = granted } } }"
				" on_startup = { events = { s.1 } }"));
			catalog.event_documents.push_back(doc);
			const auto event_node = doc->nodes[0].first_child;
			preview_catalog::event_entry e{"s.1", 0, event_node};
			e.once = e.triggered_only = true;
			for(auto f = doc->nodes[event_node].first_child; f; f = doc->nodes[f].next_sibling) if(doc->nodes[f].key == "trigger") e.trigger = f;
			catalog.country_events.push_back(e);
			catalog.once_only_events.insert("s.1");
			catalog.tag_index["AAA"] = 2;
			catalog.tag_index["REB"] = 1;
			catalog.on_actions["on_startup"].emplace_back(0u, doc->nodes[event_node].next_sibling);
			for(unsigned id = 1; id < 3; ++id)
				if(catalog.countries[id].owned || preview_special_startup_tag(catalog.countries[id].tag)) preview_fire_on_action(catalog, "on_startup", id, nullptr);
			std::mt19937 dice(1);
			preview_run_ai_events(catalog, 1444, dice);
			expect(catalog.pending_events.empty() && std::ranges::find(catalog.countries[2].flags, "granted") != catalog.countries[2].flags.end(),
				"REB did not take the startup event before the player");
		}
		{
			// add_casus_belli / reverse_add_casus_belli against the scope's own tag grant nothing (Harbor #429: original
			// EU4 keeps no self-targeted casus belli).
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].tag = "AAA";
			catalog.countries[2].tag = "BBB";
			catalog.countries[1].owned = catalog.countries[2].owned = 1;
			catalog.cb_types["cb_test"] = {};
			catalog.tag_index["AAA"] = 1;
			catalog.tag_index["BBB"] = 2;
			const auto doc = mercator::eu4::script::parse("x = { add_casus_belli = { target = AAA type = cb_test months = 12 }"
				" reverse_add_casus_belli = { target = AAA type = cb_test months = 12 } add_casus_belli = { target = BBB type = cb_test months = 12 } }");
			preview_effect_context ctx{&catalog, 1};
			preview_run_effects(doc, doc.nodes[0].first_child, ctx);
			expect(catalog.countries[1].casus_belli.size() == 1 && catalog.countries[1].casus_belli[0].target == 2, "A self-targeted casus belli was granted");
		}
		{
			// Rebels (eu4_preview_rebels.hpp): spawn_rebels' size (FUN_140a86f50), its faction and army, `win`, hostility
			// without a war, the rebel triggers, and a non-resilient army disbanding on retreat.
			preview_catalog catalog;
			catalog.countries.resize(3);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.tag = "AAA";
			c.tech = {10, 10, 10};
			c.military.land_morale = 4.0;
			c.economy.land_force_limit = 20;
			c.unit_keys[0] = "inf_a";
			catalog.countries[2].tag = "REB";
			catalog.unit_types.push_back({"inf_a", "infantry"});
			catalog.province_profiles.resize(3);
			for(auto& pr : catalog.province_profiles) pr.development = {3, 3, 3};
			catalog.owners = {0, 1, 1};
			catalog.controllers = {0, 1, 1};
			catalog.neighbors = {{}, {2}, {1}};
			catalog.water_province = {0, 0, 0};
			catalog.impassable = {0, 0, 0};
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"test_rebels = { infantry = 0.5 cavalry = 0.5 artillery = 0 morale = 0.8 resilient = no }"
				" s1 = { spawn_rebels = { type = test_rebels size = 1 win = yes } }"
				" t1 = { num_of_rebel_armies = 1 } t2 = { num_of_rebel_controlled_provinces = 1 } t3 = { has_spawned_rebels = test_rebels }"));
			catalog.event_documents.push_back(doc);
			const auto block = [&](char const* key) { for(auto n = doc->nodes[0].first_child; n; n = doc->nodes[n].next_sibling) if(doc->nodes[n].key == key) return n; return 0u; };
			preview_catalog::rebel_type_entry type{"test_rebels", 0};
			preview_read_rebel_type(*doc, block("test_rebels"), type);
			catalog.rebel_types.push_back(type);
			expect(!catalog.rebel_types[0].resilient && std::abs(catalog.rebel_types[0].cavalry - .5) < 1e-9, "Rebel type was not read");
			// 0.1 x 9 development + 5, x (1 + 10 x 0.03) = 7.67 -> 8 regiments (under the supply cap, over 2 x 3).
			expect(preview_rebel_size(catalog, 1, 1000, false) == 8, "spawn_rebels size");
			expect(preview_rebel_size(catalog, 1, 1000, true) == 1, "spawn_rebels size with as_if_faction");
			preview_effect_context ctx{&catalog, 1};
			ctx.province = 1;
			preview_run_effects(*doc, block("s1"), ctx);
			expect(catalog.armies.size() == 1 && catalog.armies[0].owner == 2 && catalog.armies[0].units.size() == 8 && catalog.armies[0].rebel_faction != 0,
				"spawn_rebels did not raise its army");
			expect(std::abs(catalog.armies[0].units[0].morale - 3.2f) < 1e-4, "Rebel morale is the country's land morale x the type's");
			expect(catalog.controllers[1] == 2, "spawn_rebels with win = yes did not hand the province to REB");
			expect(preview_armies_hostile(catalog, 1, 2) && !preview_at_war(catalog, 1, 2), "Rebels must be hostile to their country without a war");
			const preview_trigger_scope scope{&catalog, 1, 1444, 0, 1};
			expect(preview_eval_trigger(*doc, block("t1"), scope) == true && preview_eval_trigger(*doc, block("t2"), scope) == true &&
				preview_eval_trigger(*doc, block("t3"), scope) == true, "Rebel triggers");
			catalog.armies[0].state = preview_army::activity::retreating;
			preview_rebels_day(catalog, glm::vec2(100.f, 100.f));
			expect(catalog.armies[0].units.empty() && catalog.rebel_factions.empty(), "Non-resilient rebels did not disband on retreat");
			expect(preview_eval_trigger(*doc, block("t1"), scope) == false && catalog.rebel_target[1] == 1, "REB still holding a province keeps the country hostile");
		}
		{
			// Rebel factions from unrest (eu4_preview_rebels.hpp): a type's spawn_chance and defection, the weight with a province
			// ROOT and `owner` (GetMostLikelyRebel FUN_140a93950), the monthly chance (FUN_140aa6f60), factions per type and key,
			// and an uprising at 100% (FUN_140a85650) that raises armies of one faction and resets progress.
			preview_catalog catalog;
			catalog.countries.resize(3);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.tag = "AAA";
			c.culture_key = "aaa_culture";
			c.religion_key = "faith";
			c.tech = {10, 10, 10};
			c.military.land_morale = 4.0;
			c.economy.land_force_limit = 40;
			c.unit_keys[0] = "inf_a";
			catalog.countries[2].tag = "REB";
			catalog.unit_types.push_back({"inf_a", "infantry"});
			catalog.province_profiles.resize(4);
			for(auto& pr : catalog.province_profiles) { pr.development = {3, 3, 3}; pr.religion_key = "faith"; pr.culture_key = "aaa_culture"; }
			catalog.province_profiles[3].culture_key = "other_culture";
			catalog.province_profiles[1].core_countries = {1};
			catalog.owners = {0, 1, 1, 1};
			catalog.controllers = {0, 1, 1, 1};
			catalog.neighbors = {{}, {2}, {1, 3}, {2}};
			catalog.water_province = {0, 0, 0, 0};
			catalog.impassable = {0, 0, 0, 0};
			catalog.province_base_unrest = {0, 10, 10, 0};
			catalog.named_modifiers["recent_uprising"] = {{"local_unrest", -100.0}};
			catalog.player = 1;
			c.adjective = L"Aian";
			catalog.province_labels = {L"", L"One", L"Two", L"Three"};
			catalog.event_texts["REVOLT_LOG"] = L"$REBELS$ are revolting in $PROV$!";
			catalog.event_texts["plain_rebels_name"] = L"$COUNTRY$ Plain Rebels";
			auto doc = std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"plain_rebels = { infantry = 1 defection = none independence = none spawn_chance = { factor = 2"
				" modifier = { factor = 0.5 owner = { primary_culture = ROOT } } modifier = { factor = 0.25 is_core = owner } } }"
				" faith_rebels = { infantry = 1 defection = religion spawn_chance = { factor = 0.6 } }"));
			catalog.event_documents.push_back(doc);
			for(auto n = doc->nodes[0].first_child; n; n = doc->nodes[n].next_sibling) {
				preview_catalog::rebel_type_entry type{doc->nodes[n].key, 0};
				preview_read_rebel_type(*doc, n, type);
				catalog.rebel_types.push_back(type);
			}
			expect(catalog.rebel_types[0].spawn_chance && catalog.rebel_types[0].defection == 0 && !catalog.rebel_types[0].nationalist &&
				catalog.rebel_types[1].defection == 2, "spawn_chance and defection were not read");
			// Province 1: 2 x 0.5 (the owner's culture is ROOT's) x 0.25 (a core of its owner) = 0.25; province 2: 2 x 0.5 = 1;
			// province 3 (another culture, no core): 2.
			const auto weight = [&](uint16_t p, size_t t) { return preview_rebel_spawn_weight(catalog, catalog.rebel_types[t], {&catalog, 1, 1444, p, 1, 0, 0, p}); };
			expect(weight(1, 0) == 250 && weight(2, 0) == 1000 && weight(3, 0) == 2000, "spawn_chance with a province ROOT and owner");
			expect(preview_most_likely_rebel(catalog, 1).type == 1 && preview_most_likely_rebel(catalog, 1).key == "faith" &&
				preview_most_likely_rebel(catalog, 2).type == 0, "The most likely rebel type is the heaviest");
			// Monthly chance: unrest 10 in two provinces: S = 0.5 x 20 = 10, x max(0.5, 2 - 10 / 25) = 16, / 100 -> 160 per mille.
			preview_catalog::revolt_faction_entry f{0, 1, "", 0, {1, 2}};
			const std::vector<int64_t> unrest{0, 10000, 10000, 0};
			expect(preview_revolt_chance(catalog, f, unrest) == 160, "Monthly revolt chance");
			c.overextension = 1.5; // over 100%: x (1 + 2 x 1.5)
			expect(preview_revolt_chance(catalog, f, unrest) == 640, "Revolt chance with overextension");
			c.overextension = 0;
			std::mt19937 dice(3);
			catalog.today = preview_day(1);
			preview_revolts_month(catalog, dice);
			expect(catalog.revolt_factions.size() == 2 && catalog.province_revolt_faction[1] && catalog.province_revolt_faction[2] &&
				catalog.province_revolt_faction[1] != catalog.province_revolt_faction[2], "Provinces did not form a faction per type and key");
			const auto faction = catalog.province_revolt_faction[2] - 1;
			catalog.revolt_factions[faction].progress = 100000;
			preview_revolts_day(catalog, dice);
			expect(!catalog.armies.empty() && catalog.armies[0].owner == 2 && catalog.revolt_factions[faction].progress == 0,
				"A faction at 100% with unrest did not rise");
			expect(catalog.uprisings.size() > 1 && catalog.uprisings[1] == 1, "The uprising was not counted for its country");
			expect(catalog.message_log.size() == 1 && catalog.message_log[0].type == "REVOLT" && catalog.message_log[0].country == 1 &&
				catalog.message_log[0].text == L"Aian Plain Rebels are revolting in " + catalog.province_labels[catalog.message_log[0].province] + L"!",
				"The player's uprising did not log REVOLT_LOG");
			expect(std::ranges::all_of(catalog.armies, [&](auto const& a) { return a.rebel_faction == catalog.armies[0].rebel_faction; }),
				"An uprising's armies are not one faction");
			expect(std::ranges::find(catalog.province_profiles[2].event_modifiers, std::string("recent_uprising"), &preview_province_profile::timed_modifier::name) !=
				catalog.province_profiles[2].event_modifiers.end(), "The uprising's province did not get recent_uprising");
		}
		{
			// The humans' state messages (preview_log_state_messages): nothing on the first look, then a war declared on and
			// by the player, a war's end and stability changes; other countries' wars are not logged.
			preview_catalog catalog;
			catalog.countries.resize(4);
			const wchar_t* names[] = {L"", L"Aland", L"Bland", L"Cland"};
			for(unsigned i = 1; i < 4; ++i) { catalog.countries[i].name = names[i]; catalog.countries[i].owned = 1; }
			catalog.player = 1;
			catalog.event_texts = {{"DECLWAR_LOG", L"$AGRESSOR$ started the $WAR$ against us!"}, {"WEDECLWAR_LOG", L"We started the $WAR$ against $DEFENDER$."},
				{"ENDOFWARPOPUP_LOG", L"$RECIPIENT$ is now at peace with $ACTOR$."}, {"STABINCREASE_LOG", L"Our stability has increased."},
				{"STABDROP_LOG", L"Our stability has dropped."}};
			const auto last = [&] { return catalog.message_log.empty() ? std::wstring{} : catalog.message_log.back().text; };
			preview_log_state_messages(catalog);
			expect(catalog.message_log.empty(), "State messages on the first look");
			catalog.wars.push_back({{2}, {1}, L"War A"});
			catalog.wars.push_back({{2}, {3}, L"War B"});
			preview_log_state_messages(catalog);
			expect(catalog.message_log.size() == 1 && last() == L"Bland started the War A against us!", "No DECLWAR for a war on the player");
			catalog.wars.push_back({{1}, {3}, L"War C"});
			preview_log_state_messages(catalog);
			expect(last() == L"We started the War C against Cland.", "No WEDECLWAR for the player's war");
			catalog.event_texts["WEMILALLHONOUR_LOG"] = L"We joined $ACTOR$ in a war against $TARGETLIST$.";
			catalog.event_texts["MILALLHONOUR_LOG"] = L"$RECIPIENT$ joined our war against $TARGETLIST$.";
			catalog.wars[1].attackers.push_back(1); // the player joins Bland's war on Cland
			catalog.wars[2].attackers.push_back(2); // Bland joins the player's war on Cland
			preview_log_state_messages(catalog);
			expect(catalog.message_log.size() == 4 && catalog.message_log[2].text == L"We joined Bland in a war against Cland." &&
				last() == L"Bland joined our war against Cland.", "No WEMILALLHONOUR / MILALLHONOUR");
			catalog.wars[1].attackers.pop_back();
			catalog.wars.erase(catalog.wars.begin());
			preview_log_state_messages(catalog);
			expect(catalog.message_log[catalog.message_log.size() - 2].text == L"Aland is now at peace with Bland." &&
				last() == L"Aland is now at peace with Cland.", "No ENDOFWARPOPUP for the player's ended wars");
			catalog.countries[1].stability = 1;
			preview_log_state_messages(catalog);
			expect(last() == L"Our stability has increased." && catalog.message_log.size() == 7, "No STABINCREASE");
			catalog.countries[1].stability = 0;
			preview_log_state_messages(catalog);
			expect(last() == L"Our stability has dropped." && catalog.message_log.back().type == "STABDROP", "No STABDROP");
			// Battle and siege results: only humans are told, once each.
			catalog.event_texts["LANDBATTLEOVER_LOG"] = L"We $RESULT$ the $NAME$.";
			catalog.event_texts["RESULT_WON"] = L"won";
			catalog.event_texts["RESULT_LOSS"] = L"lost";
			preview_log_result(catalog, "LANDBATTLEOVER", {1, 1, 2}, false, L"Battle of Here", 0);
			expect(last() == L"We lost the Battle of Here." && catalog.message_log.size() == 9, "LANDBATTLEOVER not logged once for the human");
			preview_log_result(catalog, "LANDBATTLEOVER", {2, 3}, true, L"Battle of There", 0);
			expect(catalog.message_log.size() == 9, "A battle result logged for AI countries");
			// messagetypes.txt: a type whose blocks all have log = no (ENDOFWARPOPUP) stays out of the log.
			catalog.message_types["ENDOFWARPOPUP"] = {false, false, "cat_military", "combat"};
			catalog.message_types["STABDROP"] = {true, false, "cat_government", "gov"};
			preview_log_message(catalog, 1, "ENDOFWARPOPUP", L"peace", 0);
			preview_log_message(catalog, 1, "STABDROP", L"drop", 0);
			expect(catalog.message_log.size() == 10 && last() == L"drop", "messagetypes.txt's log = no was not honoured");
			catalog.event_texts["SIEGEUS_LOG"] = L"Our fortress in $PROV$ is under siege.";
			if(catalog.names.empty()) catalog.names.resize(1);
			catalog.names[0] = L"Here";
			preview_log_province(catalog, "SIEGEUS", 1, 0);
			preview_log_province(catalog, "SIEGEUS", 2, 0);
			expect(catalog.message_log.size() == 11 && last() == L"Our fortress in Here is under siege.", "SIEGEUS not logged for the human only");
			// popup = yes with a <TYPE>_1 line queues a DefaultPopup carrying the message's tokens; without _1 it does not.
			catalog.message_types["MILALLACCEPT"] = {true, true, "cat_military", "combat"};
			catalog.message_types["ENDOFWARPOPUP"] = {false, true, "cat_military", "combat"};
			catalog.event_texts["MILALLACCEPT_LOG"] = L"$RECIPIENT$ entered our Military Alliance.";
			catalog.event_texts["MILALLACCEPT_1"] = L"$RECIPIENT$";
			preview_log_message(catalog, 1, "MILALLACCEPT", preview_localised(catalog, "MILALLACCEPT_LOG"), 0, {{L"$RECIPIENT$", L"Bland"}});
			preview_log_message(catalog, 1, "ENDOFWARPOPUP", L"peace", 0);
			expect(last() == L"Bland entered our Military Alliance." && catalog.message_popups.size() == 1 &&
				catalog.message_popups[0].type == "MILALLACCEPT" && catalog.message_popups[0].tokens.size() == 1, "MILALLACCEPT did not queue one popup");
			catalog.message_types["LANDBATTLEOVER"] = {true, true, "cat_combat", "combat"};
			catalog.event_texts["LANDBATTLEOVER_1"] = L"$NAME$";
			preview_log_result(catalog, "LANDBATTLEOVER", {1}, true, L"Battle of Here", 0, {{L"$USNUM$", L"9000"}}, 2);
			expect(catalog.message_popups.size() == 2 && catalog.message_popups[1].other == 2 && catalog.message_popups[1].tokens.size() == 3 &&
				catalog.message_popups[1].tokens[2].second == L"9000", "LANDBATTLEOVER's popup lacks the battle tokens or the other country");
			// "Popup and Pause" pops up (even with the plain popup off) and counts a pause request.
			catalog.message_types["MILALLACCEPT"] = {true, false, "cat_military", "combat", false, true, false};
			const auto pauses = catalog.pause_popups;
			preview_log_message(catalog, 1, "MILALLACCEPT", L"x", 0);
			expect(catalog.message_popups.size() == 3 && catalog.pause_popups == pauses + 1, "A pausing message type did not pop up and request a pause");
			// "Show on map": <TYPE>_MAP with its tokens over the message's province; none without a province.
			catalog.message_types["REVOLT"] = {true, false, "cat_military", "combat", true, false, false};
			catalog.event_texts["REVOLT_MAP"] = L"$REBELS$!";
			const auto shown = catalog.map_message_count;
			preview_log_message(catalog, 1, "REVOLT", L"x", 0, {{L"$REBELS$", L"Revolt"}});
			preview_log_message(catalog, 1, "REVOLT", L"x", 2, {{L"$REBELS$", L"Revolt"}});
			expect(catalog.map_message_count == shown + 1 && catalog.map_messages.back().text == L"Revolt!" && catalog.map_messages.back().province == 2,
				"A Show on map message was not placed over its province");
		}
		{
			// CalcNationalismTag (FUN_140a91470): among a culture's countries and the core holders in its group, a core on the
			// province (+200,000) outweighs being the culture's `primary` tag (+50,000); never the owner or another group.
			preview_catalog catalog;
			catalog.countries.resize(5);
			const char* tags[] = {"", "OWN", "PRM", "COR", "FAR"};
			const char* cultures[] = {"", "own_c", "prov_c", "prov_c", "far_c"};
			for(unsigned i = 1; i < 5; ++i) { catalog.countries[i].tag = tags[i]; catalog.countries[i].culture_key = cultures[i]; catalog.countries[i].owned = 1; catalog.countries[i].religion_key = "faith"; }
			catalog.culture_groups = {{"own_c", "g"}, {"prov_c", "g"}, {"far_c", "h"}};
			catalog.culture_primary_tags = {{"prov_c", "PRM"}};
			catalog.province_profiles.resize(4);
			catalog.province_profiles[1].culture_key = "prov_c";
			catalog.province_profiles[1].religion_key = "faith";
			catalog.province_profiles[2].culture_key = "prov_c";
			catalog.province_profiles[3].culture_key = "prov_c";
			catalog.countries[2].capital = 2;
			catalog.countries[3].capital = 3;
			catalog.owners = {0, 1, 2, 3};
			expect(preview_nationalism_tag(catalog, 1) == 2, "The culture's primary tag leads without cores");
			catalog.province_profiles[1].core_countries = {1, 3, 4};
			expect(preview_nationalism_tag(catalog, 1) == 3, "A core holder of the group outweighs the primary tag; the owner and other groups never count");
			// common/revolt_triggers: COR = { always = no } leaves the primary tag.
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse("COR = { always = no }")));
			catalog.revolt_triggers["COR"] = {0, catalog.event_documents[0]->nodes[0].first_child};
			expect(preview_nationalism_tag(catalog, 1) == 2, "A tag whose revolt trigger fails is no nationalism target");
		}
		{
			// Alerts (eu4_preview_alerts.hpp): common/alerts.txt categories and banners (a mod's override, unknown and
			// unlisted names), and the conditions: an empty advisor seat, an idle merchant with a node it has power in, the
			// output sorted by id.
			preview_catalog catalog;
			const auto doc = mercator::eu4::script::parse(
				"alerts = { alert_advisor_slot = { category = LOW } merchant_idle = { category = MEDIUM } alert_bankrupt = { category = DISABLED } not_an_alert = { category = HIGH } }"
				" icon = { HIGH = \"GFX_modded_banner\" } sound = { LOW = modded_sound }");
			preview_read_alerts(doc, catalog);
			expect(catalog.alert_categories[4] == 2 && catalog.alert_categories[93] == 1 && catalog.alert_categories[0] == 3 && catalog.alert_categories[6] == 3,
				"alerts.txt categories were not read");
			expect(catalog.alert_banners[0] == "GFX_modded_banner" && catalog.alert_sounds[2] == "modded_sound" && catalog.alert_sounds[0] == "new_alert",
				"alerts.txt banners and sounds were not read");
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].advisors[0] = preview_country::advisor{};
			auto alerts = preview_player_alerts(catalog, 1, 1444, 0);
			expect(alerts == std::vector<unsigned>{4}, "An empty advisor seat did not raise alert_advisor_slot alone");
			catalog.countries[1].advisors = {preview_country::advisor{}, preview_country::advisor{}, preview_country::advisor{}};
			catalog.countries[1].start_modifiers.insert_or_assign("merchants", 1.0);
			catalog.trade_node_power.resize(3);
			alerts = preview_player_alerts(catalog, 1, 1444, 0);
			expect(alerts.empty(), "merchant_idle without a node where the country has power");
			catalog.trade_node_power[2][1] = 5;
			alerts = preview_player_alerts(catalog, 1, 1444, 0);
			expect(alerts == std::vector<unsigned>{93}, "An idle merchant with a node to go to did not raise merchant_idle");
			catalog.countries[1].advisors[1].reset();
			alerts = preview_player_alerts(catalog, 1, 1444, 0);
			expect(alerts == std::vector<unsigned>{4, 93}, "Alerts are not in id order");
		}
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].tag = "AAA"; catalog.countries[2].tag = "BBB";
			for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
			catalog.owners = {0, 2, 2};
			catalog.controllers = catalog.owners;
			catalog.province_profiles.resize(3);
			catalog.province_profiles[1].claim_countries = {1};
			const auto doc = mercator::eu4::script::parse("a = { claim = FROM } b = { core_claim = FROM }");
			const preview_trigger_scope scope{&catalog, 1, 1450, 0, 1, 2};
			const auto claim = preview_eval_trigger(doc, doc.nodes[0].first_child, scope);
			const auto core = preview_eval_trigger(doc, doc.nodes[doc.nodes[0].first_child].next_sibling, scope);
			if(!claim) std::cerr << "claim undecided\n";
			expect(claim == true, "claim = FROM with a claim on the target's province");
			expect(core == false, "core_claim = FROM must not count a claim");
			catalog.province_profiles[2].core_countries = {1};
			expect(preview_eval_trigger(doc, doc.nodes[doc.nodes[0].first_child].next_sibling, scope) == true, "core_claim = FROM with a core");
		}
		// The neighbour technology bonus (eu4.exe FUN_14093ba00 / FUN_140936f40) and neighbors_tech_discount (FUN_140cef890):
		// the lead over countries of the same technology group, x NEIGHBOURBONUS down to NEIGHBOURBONUS_CAP, rebuilt every two
		// months; a mod's defines change it.
		{
			auto run = [](double bonus, double cap) {
				preview_catalog catalog;
				catalog.countries.resize(4);
				for(unsigned c : {1u, 2u, 3u}) catalog.countries[c].owned = true;
				catalog.countries[1].technology_group_key = catalog.countries[2].technology_group_key = "western";
				catalog.countries[3].technology_group_key = "eastern";
				catalog.countries[1].tech = {3, 3, 3};
				catalog.countries[2].tech = {5, 4, 3};
				catalog.countries[3].tech = {10, 10, 10};
				if(bonus != 0) catalog.defines.values["NCountry.NEIGHBOURBONUS"] = bonus;
				if(cap != 0) catalog.defines.values["NCountry.NEIGHBOURBONUS_CAP"] = cap;
				preview_neighbor_tech_month(catalog);
				return catalog;
			};
			auto holds = [](preview_catalog const& catalog, char const* text) {
				const auto doc = mercator::eu4::script::parse(text);
				const preview_trigger_scope scope{&catalog, 1, 1450, 0, 1, 2};
				return preview_eval_trigger(doc, doc.nodes[0].first_child, scope);
			};
			auto vanilla = run(0, 0);
			auto const& c = vanilla.countries[1];
			expect(c.neighbor_tech_lead[0] == 2 && c.neighbor_tech_lead[1] == 1 && c.neighbor_tech_lead[2] == 0,
				"The neighbour technology lead must count only countries of the same technology group");
			expect(std::abs(preview_country_modifier(c, "adm_tech_cost_modifier") + 0.10) < 1e-9 &&
				std::abs(preview_country_modifier(c, "dip_tech_cost_modifier") + 0.05) < 1e-9 &&
				std::abs(preview_country_modifier(c, "mil_tech_cost_modifier")) < 1e-9, "The neighbour bonus is NEIGHBOURBONUS per level of lead");
			expect(holds(vanilla, "a = { neighbors_tech_discount = 0.1 }") == true && holds(vanilla, "a = { neighbors_tech_discount = 0.15 }") == false,
				"neighbors_tech_discount must hold when some category's discount reaches the value");
			auto& v = vanilla.countries[2];
			v.tech = {9, 9, 9};
			preview_neighbor_tech_month(vanilla);
			expect(vanilla.countries[1].neighbor_tech_lead[0] == 2, "The neighbour lead must not be rebuilt before two months pass");
			preview_neighbor_tech_month(vanilla);
			expect(vanilla.countries[1].neighbor_tech_lead[0] == 6 &&
				std::abs(preview_country_modifier(vanilla.countries[1], "adm_tech_cost_modifier") + 0.30) < 1e-9, "The neighbour lead is rebuilt every two months");
			const auto modded_bonus = run(-0.1, -0.15);
			expect(std::abs(preview_country_modifier(modded_bonus.countries[1], "adm_tech_cost_modifier") + 0.15) < 1e-9 &&
				std::abs(preview_country_modifier(modded_bonus.countries[1], "dip_tech_cost_modifier") + 0.10) < 1e-9 &&
				holds(modded_bonus, "a = { neighbors_tech_discount = 0.15 }") == true,
				"Modded NEIGHBOURBONUS / NEIGHBOURBONUS_CAP did not change the neighbour technology bonus");
		}
		// Script variables: the effects' arithmetic in thousandths, repeats, other variables and scopes, province scope,
		// nested limits, invalid and unknown operands, and the triggers at, above and below the threshold.
		{
			const auto fresh = [] {
				preview_catalog catalog;
				catalog.countries.resize(3);
				catalog.countries[1].tag = "AAA"; catalog.countries[2].tag = "BBB";
				catalog.tag_index = {{"AAA", 1u}, {"BBB", 2u}};
				catalog.owners = {0, 1};
				catalog.province_profiles.resize(2);
				catalog.province_profiles[1].original_id = 1;
				catalog.countries[1].capital = 1;
				return catalog;
			};
			const auto run = [](preview_catalog& catalog, std::string const& script, unsigned country = 1, uint16_t province = 0, unsigned from = 0) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = country; ctx.province = province; ctx.from = from;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			const auto holds = [](preview_catalog const& catalog, std::string const& script, uint16_t province = 0, unsigned from = 0) {
				const auto doc = mercator::eu4::script::parse("t = { " + script + " }");
				return preview_eval_trigger(doc, doc.nodes[0].first_child, preview_trigger_scope{&catalog, 1, 1444, province, 1, from});
			};
			// Nested conditionals: an else / else_if inside a taken branch follows its own if (one branch flag for the block's
			// children). The case reported from the compatibility analyzer: the AI gets 400, a human 200, never both.
			{
				const char* nested = "if = { limit = { always = yes } if = { limit = { ai = yes } add_treasury = 400 } else = { add_treasury = 200 } }";
				auto ai = fresh(); ai.player = 2;
				const double ai0 = ai.countries[1].military.treasury;
				run(ai, nested);
				auto human = fresh(); human.player = 1;
				const double human0 = human.countries[1].military.treasury;
				run(human, nested);
				expect(ai.countries[1].military.treasury - ai0 == 400 && human.countries[1].military.treasury - human0 == 200,
					"A nested else ran after its taken if");
				auto chain = fresh();
				const double chain0 = chain.countries[1].military.treasury;
				run(chain, "if = { limit = { always = yes } if = { limit = { always = yes } add_treasury = 5 } else_if = { limit = { always = yes } add_treasury = 1 } else = { add_treasury = 1 } }");
				run(chain, "if = { limit = { always = yes } if = { limit = { always = no } add_treasury = 1 } if = { limit = { always = yes } add_treasury = 5 } }");
				expect(chain.countries[1].military.treasury - chain0 == 10, "A nested else_if ran after its taken if, or two independent ifs did not both run");
			}
			// fire_only_once (eu4.exe TriggerEvent FUN_1406f4f40, queued delivery FUN_1402ee280, country_event FUN_1403ce910): a
			// once-only event runs once however often it is queued, is spent only when it runs, and an event already in the
			// fired set (as restored from a save's fired_events) does not run; repeatable events run every time.
			{
				auto setup = [&](preview_catalog& catalog) {
					catalog = fresh();
					catalog.countries[1].owned = catalog.countries[2].owned = true;
					catalog.player = 0;
					catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
						"country_event = { id = t.1 is_triggered_only = yes fire_only_once = yes option = { add_treasury = 1 } } "
						"country_event = { id = t.2 is_triggered_only = yes option = { add_treasury = 1 } }")));
					auto const& doc = *catalog.event_documents[0];
					const auto first = doc.nodes[0].first_child;
					catalog.country_events = {{"t.1", 0, first, 0, true, 0, false, true}, {"t.2", 0, doc.nodes[first].next_sibling, 0, true, 0, false, false}};
					catalog.once_only_events = {"t.1"};
				};
				std::mt19937 dice(1);
				auto credited = [](preview_catalog const& catalog, double before1, double before2) {
					return (catalog.countries[1].military.treasury - before1) + (catalog.countries[2].military.treasury - before2);
				};
				for(int restored = 0; restored < 2; ++restored)
					for(int once = 0; once < 2; ++once) {
						preview_catalog catalog;
						setup(catalog);
						if(restored) catalog.fired_once = {"t.1"};
						const double a = catalog.countries[1].military.treasury, b = catalog.countries[2].military.treasury;
						const std::string id = once ? "t.1" : "t.2";
						preview_queue_event(catalog, 1, id, 0, 0, catalog.today);
						preview_queue_event(catalog, 2, id, 0, 0, catalog.today);
						const size_t queued = catalog.ai_events.size();
						preview_run_ai_events(catalog, 1444, dice);
						const double expected = !once ? 2 : restored ? 0 : 1;
						const std::string message = "fire_only_once delivery: credited " + std::to_string(credited(catalog, a, b)) + " expected " +
							std::to_string(expected) + (once ? " (once-only" : " (repeatable") + (restored ? ", restored)" : ")");
						expect(credited(catalog, a, b) == expected, message.c_str());
						expect(!once || !restored || queued == 0, "A fired once-only event was queued");
						expect(!once || std::ranges::count(catalog.fired_once, std::string("t.1")) == 1, "The fired set must hold a once-only event once");
						expect(once || catalog.fired_once.size() == size_t(restored), "A repeatable event joined the fired set");
					}
				// Not spent on enqueue: a queued once-only event whose trigger fails at delivery stays unfired.
				{
					preview_catalog catalog;
					setup(catalog);
					preview_queue_event(catalog, 1, "t.1", 0, 0, catalog.today);
					catalog.countries[1].owned = false; // the recipient is gone before delivery
					preview_run_ai_events(catalog, 1444, dice);
					expect(catalog.fired_once.empty(), "A once-only event was spent without running");
					catalog.countries[1].owned = true;
					preview_queue_event(catalog, 1, "t.1", 0, 0, catalog.today);
					preview_run_ai_events(catalog, 1444, dice);
					expect(catalog.fired_once.size() == 1, "A once-only event that had not run could not fire later");
				}
				// Another human seat (catalog.humans): its events wait in seat_events, the AI does not answer them, and its player's
				// answer runs the option; a waiting once-only event is spent for everyone else.
				{
					preview_catalog catalog;
					setup(catalog);
					catalog.humans = {0, 0, 1};
					const double before = catalog.countries[2].military.treasury;
					preview_queue_event(catalog, 2, "t.2", 0, 0, catalog.today);
					preview_queue_event(catalog, 2, "t.1", 0, 0, catalog.today);
					preview_queue_event(catalog, 1, "t.1", 0, 0, catalog.today);
					preview_run_ai_events(catalog, 1444, dice);
					expect(catalog.seat_events.size() == 2 && catalog.ai_events.empty() && catalog.countries[2].military.treasury == before,
						"A human seat's event went to the AI, or a once-only event waiting for a seat was queued again");
					expect(!preview_answer_seat_event(catalog, 1, 0, 0, 1444), "A seat answered another country's event");
					// Harbor #295: an option the event does not offer is refused before anything runs or is consumed.
					expect(!preview_answer_seat_event(catalog, 2, 1, 1, 1444) && catalog.seat_events.size() == 2 && catalog.fired_once.empty(),
						"An out-of-range option consumed a seat's event or spent a once-only event");
					expect(preview_seat_event_options(catalog, 2, 1, 1444) == std::vector<size_t>{0}, "A seat's event did not offer its one option");
					expect(preview_answer_seat_event(catalog, 2, 0, 0, 1444) && catalog.countries[2].military.treasury == before + 1 && catalog.seat_events.size() == 1,
						"A seat's answer did not run its option");
				}
				// The player's window: a once-only event waiting there is spent for everyone else.
				{
					preview_catalog catalog;
					setup(catalog);
					catalog.player = 1;
					preview_queue_event(catalog, 1, "t.1", 0, 0, catalog.today);
					preview_queue_event(catalog, 2, "t.1", 0, 0, catalog.today);
					preview_queue_event(catalog, 1, "t.1", 0, 0, catalog.today);
					expect(catalog.pending_events.size() == 1 && catalog.ai_events.empty(), "A once-only event in the player's window was queued again");
				}
			}
			// The player's merchants (preview_merchant_command, send_merchant_window): collect, transfer toward a downstream link,
			// switch task, recall; refusals as FUN_1403532c0 gives them. A busy merchant is never moved by a send.
			{
				preview_catalog d;
				d.countries.resize(2);
				d.countries[1].owned = true; d.countries[1].tag = "AAA"; d.countries[1].capital = 1; d.countries[1].merchants = 1;
				// Provinces: 1 home (node 1, owned), 2 node 2's location (near, discovered), 3 node 3's (far), 4 node 4's (near, unknown).
				d.province_profiles.resize(5);
				d.owners = {0, 1, 0, 0, 0};
				for(uint16_t p = 1; p < 5; ++p) { d.province_profiles[p].original_id = p; d.province_profiles[p].trade_node_index = p; }
				d.province_profiles[2].discovered_by = {"AAA"};
				d.province_profiles[3].discovered_by = {"AAA"};
				d.army_positions = {glm::vec2(-1.f), glm::vec2(.10f, .5f), glm::vec2(.11f, .5f), glm::vec2(.60f, .5f), glm::vec2(.11f, .51f)};
				d.trade_node_location = {0, 1, 2, 3, 4};
				d.trade_outgoing = {{}, {}, {1, 3}, {}, {}};
				d.technologies[1].push_back({});
				d.technologies[1][0].modifiers = {{"trade_range", 150.0}};
				using R = preview_merchant_refusal;
				expect(preview_merchant_command_refusal(d, 1, 1, true) == R::home_transfer, "the home node cannot transfer");
				expect(preview_merchant_command_refusal(d, 1, 3, false) == R::unreachable, "a node out of range is refused");
				expect(preview_merchant_command_refusal(d, 1, 4, false) == R::unreachable, "an undiscovered node is refused");
				expect(preview_merchant_command_refusal(d, 1, 2, true, 2) == R::no_link, "a missing link is refused");
				expect(preview_merchant_command(d, 1, 2, false) == R::none && d.countries[1].merchants_placed.size() == 1 &&
					!d.countries[1].merchants_placed[0].steer, "a merchant goes to collect");
				expect(preview_merchant_command_refusal(d, 1, 2, false) == R::already_collecting, "collecting twice is refused");
				expect(preview_merchant_command(d, 1, 2, true, 1) == R::none && d.countries[1].merchants_placed[0].steer &&
					d.countries[1].merchants_placed[0].direction == 1, "the merchant switches to transfer toward link 1");
				expect(preview_merchant_command_refusal(d, 1, 2, true, 1) == R::already_transferring, "the same transfer twice is refused");
				expect(preview_merchant_command(d, 1, 1, false) == R::no_free && d.countries[1].merchants_placed.size() == 1 &&
					d.countries[1].merchants_placed[0].node == 2, "with none free nothing is sent and the busy merchant stays");
				expect(preview_merchant_recall(d, 1, 2) && d.countries[1].merchants_placed.empty(), "recall frees the merchant");
				expect(preview_merchant_command(d, 1, 1, false) == R::none && d.countries[1].merchants_placed[0].node == 1,
					"the freed merchant can collect in the home node");
				// A mod's trade_range reaches the far node.
				d.technologies[1][0].modifiers = {{"trade_range", 3000.0}};
				d.countries[1].merchants = 2;
				expect(preview_merchant_command_refusal(d, 1, 3, false) == R::none, "a larger trade_range reaches the far node");
			}
			// The player's diplomatic actions (preview_player_diplomatic_action): diplomats, cooldowns, refusals and breaking.
			{
				auto d = fresh();
				d.countries.resize(4);
				for(unsigned i = 1; i < 4; ++i) { d.countries[i].owned = true; d.countries[i].name = L"C" + std::to_wstring(i); }
				d.countries[3].overlord = 2;
				d.owners = {0, 1};
				const glm::vec2 size{100, 100};
				const auto send = [&](unsigned to, std::string_view key) { return preview_player_diplomatic_action(d, 1, to, key, size); };
				expect(send(2, "ALLIANCETITLE") == L"No diplomat is free.", "an alliance needs a free diplomat");
				d.countries[1].diplomats = 2;
				expect(send(3, "ALLIANCETITLE").find(L"subject") != std::wstring::npos, "a subject cannot ally");
				send(2, "ALLIANCETITLE");
				expect(send(2, "ALLIANCETITLE").find(L"too recently") != std::wstring::npos || !d.countries[1].allies.empty(),
					"a second offer within the diplomat cooldown is held back");
				d.countries[1].allies = {2}; d.countries[2].allies = {1};
				expect(send(2, "ALLIANCETITLE").find(L"already allied") != std::wstring::npos, "no offer to an ally");
				d.event_texts["MILALLWEBAN_LOG"] = L"We have broken our Alliance with $RECIPIENT$.";
				d.message_log.clear();
				send(2, "BREAKALLIANCETITLE");
				expect(d.countries[1].allies.empty() && d.countries[2].allies.empty(), "breaking an alliance removes it on both sides");
				expect(d.message_log.size() == 1 && d.message_log[0].text == L"We have broken our Alliance with C2." && d.message_log[0].country == 1,
					"breaking an alliance did not log MILALLWEBAN");
				d.countries[1].royal_marriages = {2}; d.countries[2].royal_marriages = {1};
				send(2, "BREAKRMTITLE");
				expect(d.countries[1].royal_marriages.empty() && d.countries[2].royal_marriages.empty(), "breaking a royal marriage removes it on both sides");
				send(2, "BUILDSPYNETWORKTITLE");
				expect(d.countries[1].spying.size() == 1 && d.countries[1].spying[0] == 2, "a spy network takes a diplomat");
				d.countries[1].improving = {3}; // a diplomat still improving relations (no improved_relation modifier here to step)
				expect(send(3, "HINT_IMPROVERELATIONS_TITLE").find(L"already improving") != std::wstring::npos, "one diplomat per country improved");
				expect(send(2, "HINT_IMPROVERELATIONS_TITLE") == L"No diplomat is free.", "both diplomats are busy");
				expect(send(2, "SENDGIFTTITLE") == L"This diplomatic action is not simulated yet.", "an unsimulated action says so");
				expect(send(1, "ALLIANCETITLE") == L"No country to address.", "no action on oneself");
			}
			// num_of_powerful_estates (FUN_140cc54f0): estates at 70 influence or more, a modifier counting towards it.
			{
				auto est = fresh();
				auto& k = est.countries[1];
				k.estate_keys = {"estate_a", "estate_b", "estate_c"};
				k.estate_influence = {75, 60, 20};
				k.estates_known = true;
				expect(holds(est, "num_of_powerful_estates = 1") == true && holds(est, "num_of_powerful_estates = 2") == false, "one estate at 70+ is powerful");
				k.estate_influence_modifiers.push_back({1, "mod", 10.0, 0});
				expect(holds(est, "num_of_powerful_estates = 2") == true, "an influence modifier makes 60 + 10 powerful");
				expect(holds(est, "NOT = { num_of_powerful_estates = 3 }") == true, "the third estate is weak");
				k.estates_known = false;
				expect(!holds(est, "num_of_powerful_estates = 3"), "a short count with undecided estates stays undecided");
			}
			auto catalog = fresh();
			auto const& vars = catalog.countries[1].variables;
			const auto at = [&](std::string const& name) { return vars.contains(name) ? vars.at(name) : INT64_MIN; };
			expect(run(catalog, "set_variable = { which = a value = 1.5 }") == 0 && at("a") == 1500, "set_variable did not set 1.5");
			expect(run(catalog, "change_variable = { which = a value = 2 }") == 0 && at("a") == 3500, "change_variable did not add");
			expect(run(catalog, "subtract_variable = { a = 0.5 }") == 0 && at("a") == 3000, "the short subtract_variable did not take away");
			expect(run(catalog, "multiply_variable = { which = a value = 1.5 }") == 0 && at("a") == 4500, "multiply_variable is not fixed point");
			expect(run(catalog, "divide_variable = { which = a value = 2 }") == 0 && at("a") == 2250, "divide_variable is not fixed point");
			expect(run(catalog, "divide_variable = { which = a value = 0 }") == 0 && at("a") == 2250, "division by zero must leave the variable");
			// round_variable: value 0 the nearest whole number, 1 up, -1 down (Anbennar's Raj vizier term, Harbor #532).
			run(catalog, "set_variable = { which = r value = 0.804 } set_variable = { which = u value = 2.1 } set_variable = { which = d value = 2.9 } set_variable = { which = n value = -1.5 } set_variable = { which = f value = -1.25 }");
			expect(run(catalog, "round_variable = { which = r value = 0 } round_variable = { which = u value = 1 } round_variable = { which = d value = -1 } round_variable = { which = n value = 0 } round_variable = { which = f value = -1 }") == 0 &&
				at("r") == 1000 && at("u") == 3000 && at("d") == 2000 && at("n") == -2000 && at("f") == -2000, "round_variable did not round to whole numbers by its mode");
			run(catalog, "set_variable = { which = tenth value = 0 }");
			for(int i = 0; i < 10; ++i) run(catalog, "change_variable = { which = tenth value = 0.1 }");
			expect(at("tenth") == 1000, "ten changes of 0.1 must make exactly 1");
			expect(run(catalog, "set_variable = { which = b which = a }") == 0 && at("b") == 2250, "set_variable from another variable");
			expect(run(catalog, "change_variable = { b = a }") == 0 && at("b") == 4500, "the short form with a variable");
			catalog.countries[2].variables["a"] = 7000;
			expect(run(catalog, "set_variable = { which = a which = FROM }", 1, 0, 2) == 0 && at("a") == 7000, "set_variable from FROM's variable");
			expect(run(catalog, "set_variable = { which = c which = BBB }") == 0 && at("c") == 0, "set_variable from a tag's unset variable");
			// Invalid: no operand, a word for a value, PREV with no country before it, a tag that is not a country.
			const auto before = vars;
			expect(run(catalog, "set_variable = { which = a }") == 1 && run(catalog, "set_variable = { which = a value = lots }") == 1 &&
				run(catalog, "set_variable = { which = a which = PREV }") == 1 && run(catalog, "change_variable = { which = a which = event_target:none }") == 1,
				"an invalid variable effect must count as unhandled");
			expect(vars == before, "an invalid variable effect changed a variable");
			// Province scope: the province's own variables.
			expect(run(catalog, "set_variable = { which = a value = 3 }", 1, 1) == 0 && catalog.province_profiles[1].variables.at("a") == 3000 && at("a") == 7000,
				"a province scope must keep its own variables");
			// PREV: the country an owned-province scope was entered from; unknown in a scope entered from a province.
			expect(run(catalog, "every_owned_province = { set_variable = { which = a which = PREV } }") == 0 && catalog.province_profiles[1].variables.at("a") == 7000,
				"set_variable from PREV in an owned province");
			expect(run(catalog, "capital_scope = { 1 = { set_variable = { which = a which = PREV } } }") == 1 && catalog.province_profiles[1].variables.at("a") == 7000,
				"PREV after a province-to-province scope must stay unknown");
			run(catalog, "set_variable = { which = a value = 3 }", 1, 1);
			// Nested in a limit.
			run(catalog, "if = { limit = { check_variable = { which = a value = 7 } } change_variable = { which = a value = 1 } }");
			run(catalog, "if = { limit = { check_variable = { which = a value = 9 } } change_variable = { which = a value = 100 } }");
			expect(at("a") == 8000, "check_variable in an if limit");
			// Triggers.
			expect(holds(catalog, "check_variable = { which = a value = 8 }") == true, "check_variable at the threshold");
			expect(holds(catalog, "check_variable = { which = a value = 8.001 }") == false, "check_variable above the value");
			expect(holds(catalog, "check_variable = { a = 7.999 }") == true, "the short check_variable");
			expect(holds(catalog, "is_variable_equal = { which = a value = 8 }") == true && holds(catalog, "is_variable_equal = { which = a value = 7 }") == false,
				"is_variable_equal");
			expect(holds(catalog, "check_variable = { which = unset value = 0 }") == true && holds(catalog, "check_variable = { which = unset value = 0.001 }") == false,
				"an unset variable must read 0");
			expect(holds(catalog, "check_variable = { which = a which = b }") == true && holds(catalog, "check_variable = { which = b which = a }") == false,
				"check_variable against another variable");
			expect(holds(catalog, "check_variable = { which = a which = FROM }", 0, 2) == true && holds(catalog, "check_variable = { which = a which = BBB }") == true,
				"check_variable against another country's variable");
			expect(!holds(catalog, "check_variable = { which = a which = PREV }").has_value(), "check_variable against an unknown scope must be undecided");
			expect(holds(catalog, "check_variable = { which = a value = 3 }", 1) == true && holds(catalog, "check_variable = { which = a value = 3.001 }", 1) == false,
				"check_variable in a province scope");
			expect(holds(catalog, "NOT = { check_variable = { which = a value = 9 } }") == true, "check_variable under NOT");
			// The same scripts give the same variables in a second catalog.
			auto again = fresh();
			for(auto* c : {&catalog, &again}) { c->countries[1].variables.clear(); c->countries[2].variables["x"] = 7000; }
			for(auto* c : {&catalog, &again})
				run(*c, "set_variable = { which = x value = 1.234 } multiply_variable = { which = x which = FROM } divide_variable = { x = 3 }", 1, 0, 2);
			expect(catalog.countries[1].variables == again.countries[1].variables && catalog.countries[1].variables.at("x") == 2879,
				"variable effects must be deterministic");
		}
		// change_culture (province scope): a culture key, ROOT's and the owner's primary culture, an unknown key and a
		// country scope counted as unhandled.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].culture_key = "cosmopolitan_french"; catalog.countries[2].culture_key = "english";
			catalog.countries[1].tag = "AAA"; catalog.countries[2].tag = "BBB";
			catalog.tag_index = {{"AAA", 1u}, {"BBB", 2u}};
			catalog.culture_groups = {{"cosmopolitan_french", "french"}, {"english", "british"}, {"breton", "french"}};
			catalog.culture_labels = {{"breton", L"Breton"}};
			catalog.owners = {0, 2};
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].culture_key = "english";
			const auto run = [&](std::string const& script, uint16_t province) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = 1; ctx.province = province;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			auto const& p = catalog.province_profiles[1];
			expect(run("change_culture = breton", 1) == 0 && p.culture_key == "breton" && catalog.province_labels[p.culture] == L"Breton",
				"change_culture to a culture key");
			expect(run("change_culture = ROOT", 1) == 0 && p.culture_key == "cosmopolitan_french", "change_culture = ROOT");
			expect(run("change_culture = owner", 1) == 0 && p.culture_key == "english", "change_culture = owner");
			expect(run("change_culture = martian", 1) == 1 && p.culture_key == "english", "an unknown culture must be unhandled");
			const auto doc = mercator::eu4::script::parse("t = { culture = english }");
			expect(preview_eval_trigger(doc, doc.nodes[0].first_child, preview_trigger_scope{&catalog, 2, 1444, 1}) == true, "the culture trigger after change_culture");
		}
		// num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with: own and vassal provinces count, a tributary's not.
		{
			preview_catalog catalog;
			catalog.countries.resize(4);
			catalog.countries[2].overlord = 1; catalog.countries[2].subject_type = "vassal";
			catalog.countries[3].overlord = 1; catalog.countries[3].subject_type = "tributary_state";
			catalog.owners = {0, 1, 2, 3, 3};
			catalog.province_profiles.resize(5);
			for(auto& p : catalog.province_profiles) p.culture_key = "breton";
			const auto holds = [&](std::string const& n) {
				const auto doc = mercator::eu4::script::parse("t = { num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with = { value = " + n + " culture = breton } }");
				return preview_eval_trigger(doc, doc.nodes[0].first_child, preview_trigger_scope{&catalog, 1, 1444});
			};
			expect(holds("2") == true && holds("3") == false, "non-sovereign subjects' provinces count, a tributary's do not");
			const auto own = mercator::eu4::script::parse("t = { num_of_owned_provinces_with = { value = 2 culture = breton } }");
			expect(preview_eval_trigger(own, own.nodes[0].first_child, preview_trigger_scope{&catalog, 1, 1444}) == false, "num_of_owned_provinces_with counts only own provinces");
		}
		// change_trade_goods: key, label, price and force limits move with the good; an unknown good is unhandled.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.owners = {0, 1};
			catalog.province_profiles.resize(2);
			catalog.province_land_forcelimit = {0, 0.5};
			catalog.province_naval_forcelimit = {0, 0};
			auto& p = catalog.province_profiles[1];
			p.goods_key = "grain"; p.goods_base_price = 2.5; p.goods_land_forcelimit = 0.5;
			catalog.goods_defs = {{"grain", {"grain", 0, 1, 2.5, 0.5, 0}}, {"naval_supplies", {"naval_supplies", 0, 1, 2, 0, 0.5}}};
			catalog.goods_labels = {{"naval_supplies", L"Naval Supplies"}};
			const auto run = [&](std::string const& script) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = 1; ctx.province = 1;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			expect(run("change_trade_goods = naval_supplies") == 0 && p.goods_key == "naval_supplies" && p.goods_base_price == 2 &&
				catalog.province_land_forcelimit[1] == 0 && catalog.province_naval_forcelimit[1] == 0.5 && catalog.province_labels[p.goods] == L"Naval Supplies",
				"change_trade_goods moves key, price, force limits and label");
			expect(run("change_trade_goods = unobtainium") == 1 && p.goods_key == "naval_supplies", "an unknown good must be unhandled");
		}
		// export_to_variable: game values into variables, from this scope or `who`; unknown values are unhandled.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].tag = "AAA"; catalog.countries[2].tag = "BBB";
			catalog.tag_index = {{"AAA", 1u}, {"BBB", 2u}};
			catalog.countries[1].military.treasury = 123.4567;
			catalog.countries[2].ruler_skills = {4, 2, 6};
			catalog.countries[1].total_development = 50;
			catalog.owners = {0, 1};
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].development = {3, 4, 2};
			const auto run = [&](std::string const& script, uint16_t province = 0) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = 1; ctx.province = province; ctx.year = 1450;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			auto const& v = catalog.countries[1].variables;
			expect(run("export_to_variable = { which = t value = treasury }") == 0 && v.at("t") == 123457, "export treasury");
			expect(run("export_to_variable = { variable_name = m value = MIL who = BBB }") == 0 && v.at("m") == 6000, "export another ruler's skill");
			expect(run("export_to_variable = { which = y value = trigger_value:is_year }") == 0 && v.at("y") == 1450000, "export the year");
			expect(run("export_to_variable = { which = d value = trigger_value:development }", 1) == 0 && catalog.province_profiles[1].variables.at("d") == 9000,
				"export a province's development");
			expect(run("export_to_variable = { which = o value = opinion who = BBB }") == 1 && !v.contains("o"), "an unhandled value must not set the variable");
		}
		// The AI's institution embrace (FUN_14009d370): cost under ai_will_do x regular income, borrowing the shortfall.
		{
			const auto setup = [](preview_catalog& catalog, double tax, double treasury, std::string const& will) {
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				catalog.countries[1].economy.monthly_tax = tax;
				catalog.countries[1].military.treasury = treasury;
				catalog.owners = {0, 1, 1};
				catalog.province_profiles.resize(3);
				for(auto& p : catalog.province_profiles) { p.kind = preview_province_kind::land; p.development = {4, 3, 3}; }
				catalog.start_days = 1444 * 365;
				catalog.institution_keys = {"renaissance"};
				catalog.institution_names = {L"Renaissance"};
				catalog.institution_spawned = {1};
				catalog.institutions_started = true;
				catalog.province_institutions = {{0.f}, {100.f}, {0.f}}; // half the development holds it: cost 2.5 x 10 = 25
				catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
					"renaissance = { ai_will_do = { " + will + " } }")));
				preview_catalog::institution_def def;
				def.document = 0;
				auto const& doc = *catalog.event_documents[0];
				def.ai_will_do = doc.nodes[doc.nodes[0].first_child].first_child; // renaissance -> ai_will_do
				catalog.institutions = {def};
			};
			const auto embraced = [](preview_catalog const& catalog) { return !catalog.countries[1].institutions.empty(); };
			{ preview_catalog catalog; setup(catalog, 1.0, 100, "factor = 24"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(!embraced(catalog), "a cost of 25 above 24 x 1.0 income must wait"); }
			{ preview_catalog catalog; setup(catalog, 1.1, 100, "factor = 24"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(embraced(catalog) && std::abs(catalog.countries[1].military.treasury - 75) < 1e-9 && catalog.countries[1].military.loans.empty(),
					"a cost of 25 under 24 x 1.1 income is paid from the treasury"); }
			{ preview_catalog catalog; setup(catalog, 2.0, 10, "factor = 24"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(embraced(catalog) && catalog.countries[1].military.loans.size() == 2, "a shortfall of 15 is borrowed (2 loans of 10)"); }
			{ preview_catalog catalog; setup(catalog, 1.5, 10, "factor = 24"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(!embraced(catalog), "with a shortfall the bar rises by 1 / q (q = 13.75 / 25)"); }
			// A mod's ai_will_do changes the decision: factor 0 never embraces, a modifier that holds raises the weight.
			{ preview_catalog catalog; setup(catalog, 5.0, 100, "factor = 0"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(!embraced(catalog), "ai_will_do factor 0 must never embrace"); }
			{ preview_catalog catalog; setup(catalog, 1.0, 100, "factor = 12 modifier = { factor = 3 always = yes }"); preview_ai_embrace_month(catalog, 1, nullptr);
				expect(embraced(catalog), "a holding modifier multiplies the weight (12 x 3 x 1.0 >= 25)"); }
		}
		// Assigning leaders (FUN_140862a70, FUN_140862fa0): a general moves from its old army, the new army's old general
		// is unassigned; refused in combat, embarked or in an enemy's province; admirals do not lead armies.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].owned = catalog.countries[2].owned = true;
			catalog.management.resize(3);
			auto& record = catalog.management[1];
			record.leaders = {L"General \u00b7 Alpha", L"General \u00b7 Beta", L"Admiral \u00b7 Gamma"};
			record.leader_frames = {{1, 3, 2, 1, 1}, {1, 1, 4, 2, 1}, {2, 2, 2, 2, 2}};
			catalog.owners.assign(8, 1);
			catalog.owners[6] = 2;
			catalog.water_province.assign(8, false);
			for(int i = 0; i < 2; ++i) {
				preview_army a;
				a.owner = 1; a.location = 5; a.name = i ? L"Second" : L"First";
				a.units.push_back(preview_regiment{});
				catalog.armies.push_back(a);
			}
			expect(preview_assign_leader(catalog, 0, 0) && catalog.armies[0].general == L"Alpha" && catalog.armies[0].general_pips == std::array<int, 4>{2, 1, 0, 0},
				"a general was not put in command with its pips");
			expect(!preview_assign_leader(catalog, 0, 2), "an admiral was put in command of an army");
			expect(preview_assign_leader(catalog, 1, 0) && catalog.armies[0].general.empty() && catalog.armies[0].leader == -1 &&
				catalog.armies[1].leader == 0, "a general reassigned did not leave its old army");
			expect(preview_assign_leader(catalog, 1, 1) && preview_leader_army(catalog, 1, 0) == SIZE_MAX && catalog.armies[1].general == L"Beta",
				"the army's previous general was not unassigned");
			catalog.armies[1].state = preview_army::activity::fighting;
			expect(preview_leader_reassign_refusal(catalog, 1, 1) == "SELECT_LEADER_IN_COMBAT" && !preview_assign_leader(catalog, 0, 1) &&
				!preview_remove_leader(catalog, 1), "a general in combat was reassigned");
			catalog.armies[1].state = preview_army::activity::idle;
			catalog.armies[1].location = 6;
			catalog.wars.push_back({});
			catalog.wars.back().attackers = {1};
			catalog.wars.back().defenders = {2};
			expect(preview_leader_reassign_refusal(catalog, 1, 1) == "SELECT_LEADER_IN_HOSTILE_TERRITORY", "a general in an enemy's province was reassigned");
			catalog.wars.clear();
			expect(preview_leader_reassign_refusal(catalog, 1, 1).empty() && preview_remove_leader(catalog, 1) && catalog.armies[1].general.empty(),
				"No Leader did not remove the general");
			// Dismiss and detach (FUN_140fac140): a commanding leader cannot be dismissed; detaching needs a unit; a
			// dismissed leader keeps its registry entry with today as its death and leaves the list.
			record.roster = {{1, 1, L"Alpha", {2, 1, 0, 0}, 0, INT_MAX}, {2, 1, L"Beta", {0, 3, 1, 0}, 0, INT_MAX}, {3, 2, L"Gamma", {1, 1, 1, 1}, 0, INT_MAX}};
			catalog.start_days = 1444 * 365;
			catalog.today = 10;
			expect(preview_assign_leader(catalog, 0, 0) && preview_dismiss_leader_refusal(catalog, 1, 0) == "CV_MILITARY_DISMISS_LEADER_NOTCOMM" &&
				!preview_dismiss_leader(catalog, 1, 0), "a commanding leader was dismissed");
			expect(preview_detach_leader_refusal(catalog, 1, 1) == "CV_MILITARY_DETACH_LEADER_NOATTACHED" && !preview_detach_leader(catalog, 1, 1),
				"a leader without a unit was detached");
			expect(preview_detach_leader(catalog, 1, 0) && catalog.armies[0].general.empty() && preview_dismiss_leader(catalog, 1, 0) &&
				record.roster[0].death == 1444 * 365 + 10 && !preview_leader_listed(catalog, 1, 0) && preview_leader_listed(catalog, 1, 1) &&
				!preview_assign_leader(catalog, 0, 0), "detach then dismiss did not retire the leader");
		}
		// Leader upkeep (FUN_140384a60, pools FUN_1403841b0 / FUN_140384450): land leaders over whole free_leader_pool plus
		// whole free_land_leader_pool (with the land_forcelimit static per 100 force limit) cost LEADER_MAINTENANCE_COST
		// military power each; admirals cost diplomatic; the AI's ai_nation adds to the pool; dead leaders do not count.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			catalog.player = 1;
			catalog.ai_nation_leader_pool = 1;
			catalog.forcelimit_land_leader_pool = 1.25;
			catalog.management.resize(3);
			for(size_t id = 1; id < 3; ++id) {
				catalog.countries[id].owned = true;
				catalog.countries[id].start_modifiers["free_leader_pool"] = 1;
				auto& r = catalog.management[id];
				r.leaders = {L"a", L"b", L"c", L"d"};
				r.leader_frames = {{1, 1, 1, 1, 1}, {1, 1, 1, 1, 1}, {3, 1, 1, 1, 1}, {2, 1, 1, 1, 1}};
				r.roster = {{1, 1, L"a", {}, 0, INT_MAX}, {2, 1, L"b", {}, 0, INT_MAX}, {3, 3, L"c", {}, 0, INT_MAX}, {4, 2, L"d", {}, 0, INT_MAX}};
			}
			expect(preview_leader_upkeep(catalog, 1, 2) == 2 && preview_leader_upkeep(catalog, 1, 1) == 0 && preview_leader_upkeep(catalog, 1, 0) == 0,
				"the player's three land leaders over a pool of 1 did not cost 2 military power");
			expect(preview_leader_upkeep(catalog, 2, 2) == 1, "ai_nation's free_leader_pool did not count for the AI");
			catalog.countries[1].economy.land_force_limit = 80; // 1.25 x 0.8 = 1 more
			expect(preview_leader_upkeep(catalog, 1, 2) == 1, "80 force limit did not add a free land leader");
			catalog.management[1].roster[0].death = 0;
			expect(preview_leader_upkeep(catalog, 1, 2) == 0, "a dead general still cost upkeep");
			catalog.management[2].leader_frames.push_back({2, 1, 1, 1, 1});
			catalog.management[2].leader_frames.push_back({4, 1, 1, 1, 1});
			catalog.defines.values["NMilitary.LEADER_MAINTENANCE_COST"] = 3; // a mod's cost
			expect(preview_leader_upkeep(catalog, 2, 1) == 3 && preview_leader_upkeep(catalog, 2, 2) == 3, "a mod's leader cost was not used");
		}
		// A missionary records the day it was sent (for native saves, Harbor #121).
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.countries[1].religion_key = "catholic";
			catalog.countries[1].start_modifiers["missionaries"] = 1;
			catalog.owners.assign(3, 1);
			catalog.province_profiles.resize(3);
			catalog.province_profiles[2].religion_key = "orthodox";
			catalog.today = 77;
			expect(preview_send_missionary(catalog, 1, 2, false) && catalog.missionaries.size() == 1 && catalog.missionaries[0].sent == 77,
				"a missionary did not record the day it was sent");
		}
		// Forced march (FUN_1403809e0 eligibility, FUN_1409526d0 case 8 cost, FUN_140d59df0 charge).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.countries[1].military.power[2] = 5;
			catalog.technologies[0].resize(16);
			catalog.technologies[0][15].unlocks.push_back("may_force_march");
			preview_army a;
			a.owner = 1; a.units.push_back(preview_regiment{});
			catalog.armies.push_back(a);
			preview_army f = a; f.navy = true;
			catalog.armies.push_back(f);
			expect(preview_force_march_refusal(catalog, 0) == "NOT_TECH_FOR_FORCE_MARCH", "forced march allowed below the may_force_march technology");
			catalog.countries[1].tech[0] = 15;
			expect(preview_force_march_refusal(catalog, 1) == "NOT_AN_ARMY_FM", "a fleet could force march");
			catalog.armies[0].path.push_back(3);
			expect(preview_force_march_refusal(catalog, 0) == "IS_MOVING_FM", "a moving army could start a forced march");
			catalog.armies[0].path.clear();
			expect(preview_toggle_force_march(catalog, 0) && catalog.armies[0].forced_march, "forced march did not turn on");
			expect(preview_force_march_refusal(catalog, 0) == "ALREADY_ON_FM", "forced march was not reported as already on");
			// Each step costs PS_FORCE_MARCH (2); it turns off when the power left (1) is below the next cost.
			preview_force_march_charge(catalog, catalog.armies[0]);
			expect(catalog.countries[1].military.power[2] == 3 && catalog.armies[0].forced_march, "a forced march step did not cost PS_FORCE_MARCH");
			preview_force_march_charge(catalog, catalog.armies[0]);
			expect(catalog.countries[1].military.power[2] == 1 && !catalog.armies[0].forced_march, "forced march did not stop without power for the next step");
			expect(preview_force_march_refusal(catalog, 0) == "NOFM_NO_POINTS", "forced march allowed without the military power");
			// Modded: force_march_free makes it cost nothing; a modded PS_FORCE_MARCH and all_power_cost scale it.
			catalog.countries[1].start_modifiers["force_march_free"] = 1;
			expect(preview_force_march_cost(catalog, catalog.countries[1]) == 0 && preview_force_march_refusal(catalog, 0).empty(), "force_march_free did not make forced march free");
			catalog.countries[1].start_modifiers.erase("force_march_free");
			catalog.countries[1].start_modifiers["all_power_cost"] = 0.5;
			catalog.defines.values["NCountry.PS_FORCE_MARCH"] = 10;
			expect(preview_force_march_cost(catalog, catalog.countries[1]) == 15, "PS_FORCE_MARCH and all_power_cost did not set the cost");
			// enable_forced_march allows it without the technology.
			catalog.countries[1].tech[0] = 3;
			catalog.countries[1].start_modifiers["enable_forced_march"] = 1;
			expect(preview_may_force_march(catalog, catalog.countries[1]), "enable_forced_march did not allow forced march");
		}
		// Army speed (FUN_1401a6800): 1 + movement_speed + maneuver x 0.05 + FORCE_MARCH_FACTOR, times the slowest unit
		// kind's speed relative to infantry (artillery first).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.owners.assign(2, 1);
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "infantry";
			catalog.unit_types[1].kind = "artillery";
			preview_army a;
			a.owner = 1; a.location = 1; a.units.push_back(preview_regiment{});
			auto const& rules = catalog.sim_rules;
			const auto same_speed = [](double x, double y) { return std::abs(x - y) < 1e-6; };
			expect(same_speed(preview_army_speed_factor(catalog, a, rules), 1.0), "an unled army's speed factor is not 1");
			a.general = L"g"; a.general_pips[2] = 3;
			expect(same_speed(preview_army_speed_factor(catalog, a, rules), 1.15), "a maneuver 3 general did not add 15% speed");
			a.forced_march = true;
			catalog.countries[1].start_modifiers["movement_speed"] = 0.1;
			expect(same_speed(preview_army_speed_factor(catalog, a, rules), 1.75), "forced march and movement_speed did not add to the multiplier");
			// Modded unit speeds: artillery sets the pace.
			catalog.defines.values["NMilitary.ARTILLERY_SPEED"] = 0.35;
			a.forced_march = false; a.general.clear(); catalog.countries[1].start_modifiers.clear();
			a.units.push_back(preview_regiment{uint16_t(1)});
			expect(same_speed(preview_army_speed_factor(catalog, a, rules), 0.5), "artillery did not set the army's speed");
		}
		// Ordering an assault (FUN_140381070 check; FUN_140951980 type 9 cost).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.owners = {0, 2};
			catalog.controllers = {0, 2};
			catalog.province_profiles.resize(2);
			catalog.unit_types.push_back({"inf", "infantry"});
			preview_army a;
			a.owner = 1;
			a.location = 1;
			a.units.push_back(preview_regiment{0, 1.f, 2.f});
			catalog.armies.push_back(a);
			expect(preview_assault_refusal(catalog, 0) == "NOAS_NO_FORT", "an assault was allowed without a fort");
			catalog.province_profiles[1].fort_level = 2;
			expect(preview_assault_refusal(catalog, 0) == "NOAS_NO_BREACH", "an assault was allowed without a breach");
			catalog.sieges.push_back({1, 1});
			catalog.sieges[0].breaches = 1;
			expect(preview_assault_refusal(catalog, 0) == "NOAS_NO_POINTS", "an assault was allowed without military power");
			catalog.countries[1].military.power[2] = 7;
			catalog.armies[0].units[0].morale = .4f;
			expect(preview_assault_refusal(catalog, 0) == "NOAS_LOW_MORALE", "an assault was allowed below half morale");
			catalog.armies[0].units[0].morale = 2.f;
			catalog.countries[1].start_modifiers["assault_fort_cost_modifier"] = -.5;
			catalog.defines.values["NCountry.PS_ASSAULT"] = 10;
			expect(preview_order_assault(catalog, 0) && catalog.sieges[0].assaulting && catalog.countries[1].military.power[2] == 2,
				"the assault did not start for PS_ASSAULT x (1 + assault_fort_cost_modifier)");
			expect(preview_assault_refusal(catalog, 0) == "NOAS_ALREADY_ASSAULTING", "an assault could be ordered twice");
			catalog.sieges[0].assaulting = false;
			catalog.named_modifiers["cheap_walls"] = {{"local_assault_fort_cost_modifier", -.3}};
			catalog.province_profiles[1].event_modifiers.push_back({"cheap_walls"});
			expect(preview_assault_cost(catalog, catalog.countries[1], 1) == 2, "local_assault_fort_cost_modifier did not lower the assault's cost");
			catalog.controllers[1] = 1;
			expect(preview_assault_refusal(catalog, 0) == "NOAS_YOU_ARE_DEFENDING", "an assault was allowed on one's own fort");
		}
		// Scorched earth (FUN_140344a40 check, FUN_140d58840 effect, the scorched_earth modifier's terms).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.owners = {0, 2, 1};
			catalog.controllers = {0, 0, 0};
			catalog.province_profiles.resize(3);
			catalog.province_devastation = {0, 0, 0};
			catalog.named_modifiers["scorched_earth"] = {{"local_hostile_movement_speed", -.5}, {"local_monthly_devastation", .25}};
			preview_army a;
			a.owner = 1;
			a.location = 1;
			catalog.armies.push_back(a);
			catalog.countries[1].military.power[2] = 4;
			const auto has = [&](std::string_view key) { const auto list = preview_scorch_refusals(catalog, 0); return std::ranges::find(list, key) != list.end(); };
			expect(has("NO_SCORCH_OTHER") && has("NO_SCORCH_AT_WAR") && has("NOSE_NO_POINTS"), "scorch was allowed in a foreign province at peace without power");
			preview_catalog::war w;
			w.attackers = {1};
			w.defenders = {2};
			catalog.wars = {w};
			catalog.countries[1].military.power[2] = 9;
			expect(preview_scorch_refusals(catalog, 0).empty(), "scorch was refused in an enemy province at war");
			const double before = preview_army_speed_factor(catalog, catalog.armies[0], catalog.sim_rules);
			expect(preview_scorch_earth(catalog, 0, 100), "scorch failed");
			expect(catalog.countries[1].military.power[2] == 4 && catalog.province_devastation[1] == 10 &&
				catalog.province_profiles[1].event_modifiers.size() == 1 && catalog.province_profiles[1].event_modifiers[0].until == 100 + 60 * 30,
				"scorch did not cost PS_SCORCH_EARTH, add 10 devastation and scorched_earth for 60 months");
			expect(has("NO_SCORCH_ALREADY") && std::abs(preview_province_timed_modifier(catalog, 1, "local_monthly_devastation") - .25) < 1e-9,
				"a scorched province could be scorched again or lost its monthly devastation");
			expect(preview_army_speed_factor(catalog, catalog.armies[0], catalog.sim_rules) < before, "scorched earth did not slow hostile armies");
			// A mod's defines: impact 95 is clamped to 100 and leaves the province above the 90 limit.
			catalog.defines.values["NMilitary.SCORCHED_DEVASTATION_IMPACT"] = 95;
			catalog.defines.values["NCountry.PS_SCORCH_EARTH"] = 1;
			catalog.armies[0].location = 2;
			expect(preview_scorch_earth(catalog, 0, 100) && catalog.province_devastation[2] == 95 && catalog.countries[1].military.power[2] == 3, "modded scorch values were not used");
			catalog.province_profiles[2].event_modifiers.clear();
			expect(has("NO_SCORCH_HI_DEVASTATION"), "a province devastated past 90 could be scorched");
		}
		// Attaching (FUN_141487390 / FUN_140d565b0): a follower keeps its leader's march at the slower speed, and leaves when
		// ordered elsewhere.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			catalog.owners = {0, 1, 1, 1};
			catalog.controllers = {0, 0, 0, 0};
			catalog.province_profiles.resize(4);
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "infantry";
			catalog.unit_types[1].kind = "artillery";
			preview_army leader, follower, foreign;
			leader.owner = follower.owner = 1;
			foreign.owner = 2;
			leader.location = follower.location = foreign.location = 1;
			leader.units = {{0, 1.f, 1.f}};
			follower.units = {{1, 1.f, 1.f}};
			foreign.units = {{0, 1.f, 1.f}};
			catalog.armies = {leader, follower, foreign};
			expect(preview_can_attach(catalog, 1, 0) && !preview_can_attach(catalog, 1, 2) && !preview_can_attach(catalog, 1, 1),
				"attach targets: an own army should qualify, a foreign army without allow-attach or the army itself not");
			catalog.armies[2].allow_attach = true;
			expect(!preview_can_attach(catalog, 1, 2), "a non-allied foreign army qualified");
			expect(preview_toggle_attach(catalog, 1) && catalog.armies[1].attached_to == 0, "the army did not attach to its own army");
			auto& l = catalog.armies[0];
			l.path = {2};
			l.state = preview_army::activity::moving;
			l.travel_days = 4;
			l.general = L"General";
			l.general_pips = {0, 0, 4, 0}; // maneuver 4: +20% speed, which the follower lacks
			std::mt19937 dice(1);
			const double slow = preview_army_speed_factor(catalog, catalog.armies[1], catalog.sim_rules);
			expect(slow < preview_army_speed_factor(catalog, l, catalog.sim_rules), "the led army was not faster than its follower");
			int days = 0;
			for(; days < 40 && catalog.armies[0].location != 2; ++days) preview_advance_military_day(catalog, dice, {1.f, 1.f});
			expect(catalog.armies[0].location == 2 && catalog.armies[1].location == 2 && days == int(std::ceil(4.0 / slow - 1e-9)),
				"the leader did not march at the follower's speed, or the follower was left behind");
			expect(catalog.armies[1].attached_to == 0, "the follower left its leader");
			preview_toggle_attach(catalog, 1);
			expect(catalog.armies[1].attached_to == UINT_MAX, "attach did not toggle off");
		}
		// Two allies reaching an enemy army on the same day fight one battle: the second joins the first's side (Harbor #238).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(4);
			catalog.owners = {0, 2, 2, 2};
			catalog.controllers = {0, 2, 2, 2};
			catalog.province_profiles.resize(4);
			catalog.unit_types.resize(1);
			catalog.unit_types[0].kind = "infantry";
			catalog.wars.resize(1);
			catalog.wars[0].attackers = {1, 3};
			catalog.wars[0].defenders = {2};
			preview_army first, defender, second;
			first.owner = 1; defender.owner = 2; second.owner = 3;
			first.location = second.location = 1;
			defender.location = 2;
			first.units = defender.units = second.units = {{0, 1.f, 1.f}};
			for(auto* a : {&first, &second}) { a->path = {2}; a->state = preview_army::activity::moving; a->travel_days = 1; }
			catalog.armies = {first, defender, second};
			std::mt19937 dice(1);
			preview_advance_military_day(catalog, dice, {1.f, 1.f});
			expect(catalog.battles.size() == 1 && catalog.armies[0].battle == 0 && catalog.armies[1].battle == 0 && catalog.armies[2].battle == 0 &&
				catalog.battles[0].attacker.armies.size() == 2 && catalog.battles[0].defender.armies == std::vector<unsigned>{1},
				"a second arrival started its own battle instead of joining the one fought there");
		}
		// Reorganizing: single regiments and whole kinds move between two units; a new unit is made on the first transfer.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "infantry";
			catalog.unit_types[1].kind = "cavalry";
			preview_army a;
			a.owner = 1;
			a.location = 1;
			a.units = {{0, 1.f, 1.f}, {1, 1.f, 1.f}, {0, 0.5f, 1.f}};
			a.general = L"G";
			catalog.armies = {a};
			const size_t made = preview_reorg_transfer(catalog, 0, SIZE_MAX, {1});
			expect(made == 1 && catalog.armies[1].units.size() == 1 && catalog.armies[1].units[0].type == 1 && catalog.armies[0].units.size() == 2,
				"reorg: the first transfer did not make a new unit with the cavalry");
			expect(preview_reorg_transfer(catalog, 0, 1, preview_regiments_of_kind(catalog, 0, "infantry")) == 1 && catalog.armies[1].units.size() == 3 &&
				catalog.armies[0].units.empty() && catalog.armies[0].general.empty(), "reorg: moving every infantry did not empty the first unit and free its leader");
			catalog.armies[1].state = preview_army::activity::fighting;
			expect(preview_reorg_transfer(catalog, 1, SIZE_MAX, {0}) == SIZE_MAX, "reorg: a unit in combat reorganized");
		}
		// A peace ends the sieges between its sides at once (Harbor #232); a siege in another war stays.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(5);
			for(auto& k : catalog.countries) k.owned = 1;
			catalog.owners = {0, 2, 4};
			catalog.controllers = {0, 2, 4};
			catalog.province_profiles.resize(3);
			catalog.wars.resize(2);
			catalog.wars[0].attackers = {1}; catalog.wars[0].defenders = {2};
			catalog.wars[1].attackers = {3}; catalog.wars[1].defenders = {4};
			catalog.sieges.push_back({1, 1});
			catalog.sieges.push_back({2, 3});
			double taken = 0;
			const std::vector<uint16_t> none;
			preview_enforce_peace(catalog, 0, true, &taken, &none, 0.0);
			expect(catalog.wars.size() == 1 && catalog.sieges.size() == 1 && catalog.sieges[0].province == 2, "the peace left its siege, or lifted another war's");
		}
		// A state is dropped when its country cedes its last province in the area, kept while one remains.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			for(auto& k : catalog.countries) k.owned = 1;
			catalog.owners = {0, 2, 2, 2};
			catalog.controllers = {0, 1, 1, 2};
			catalog.province_profiles.resize(4);
			catalog.province_profiles[1].area_key = "lost";
			catalog.province_profiles[2].area_key = "split"; catalog.province_profiles[3].area_key = "split";
			catalog.states = {{"lost|2", true}, {"split|2", true}, {"lost|1", true}};
			catalog.wars.resize(1);
			catalog.wars[0].attackers = {1}; catalog.wars[0].defenders = {2};
			double taken = 0;
			const std::vector<uint16_t> chosen{1, 2};
			preview_enforce_peace(catalog, 0, true, &taken, &chosen, 1000.0);
			expect(catalog.owners[1] == 1 && !catalog.states.contains("lost|2") && catalog.states.contains("split|2") && catalog.states.contains("lost|1"),
				"a ceded area's state was kept, or a state with a remaining province (or the winner's) was dropped");
		}
		// Promote mercantilism (FUN_1403f47a0 / FUN_1409526d0 case 0x1a / executor 0x1a).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			preview_country c;
			c.mercantilism = 10;
			c.start_modifiers["mercantilism_cost"] = -0.25;
			c.military.power[1] = 74;
			expect(preview_promote_mercantilism_cost(catalog, c) == 75 && std::string(preview_promote_mercantilism_refusal(catalog, c)) == "NO_PROMOTE_MERC_NO_POINTS",
				"promote mercantilism's cost is not 100 x (1 + mercantilism_cost), or it is allowed without the power");
			c.military.power[1] = 80;
			expect(preview_promote_mercantilism(catalog, c) && c.mercantilism == 11 && c.military.power[1] == 5, "promote mercantilism did not add 1 for 75 diplomatic power");
			c.mercantilism = 100;
			c.military.power[1] = 500;
			expect(std::string(preview_promote_mercantilism_refusal(catalog, c)) == "ALREADY_MAX_MERC", "promote mercantilism is allowed at 100");
		}
		// Strengthen government (FUN_1403f78e0 / FUN_1409526d0 case 0x23 / FUN_1403f8520): the value by eu4.exe's order,
		// the military power cost, the gain from the defines (a mod's here), the refusals.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			preview_country c;
			expect(std::string(preview_strengthen_government_refusal(catalog, c)) == "-", "a government with no legitimacy-like value could strengthen");
			c.gov_monarchy = true;
			c.legitimacy = 95;
			c.military.power[2] = 150;
			expect(std::string(preview_strengthen_government_refusal(catalog, c)) == "-", "strengthening was allowed without Rights of Man");
			catalog.active_dlcs.push_back("Rights of Man");
			c.military.power[2] = 99;
			expect(std::string(preview_strengthen_government_refusal(catalog, c)) == "STR_GOV_NO_POINTS", "strengthening was allowed under 100 military power");
			c.military.power[2] = 150;
			expect(preview_strengthen_government(catalog, c) && c.legitimacy == 100 && c.military.power[2] == 50, "a monarchy did not gain legitimacy (capped at 100) for 100 military power");
			expect(std::string(preview_strengthen_government_refusal(catalog, c)) == "STR_GOV_ALREADY_MAX_LEGITIMACY", "strengthening was allowed at 100 legitimacy");
			c.gov_monarchy = false;
			c.gov_republic = c.gov_meritocracy = true; // meritocracy comes before republican tradition
			c.military.power[2] = 100;
			catalog.defines.values["NCountry.STRENGTHEN_GOVERNMENT_MERITOCRACY"] = 7; // a mod's gain
			expect(preview_strengthen_government(catalog, c) && c.meritocracy == 7 && c.republican_tradition == 0, "meritocracy did not take precedence, or a mod's gain was not used");
			c.gov_meritocracy = false;
			c.military.power[2] = 100;
			expect(preview_strengthen_government(catalog, c) && c.republican_tradition == 3, "a republic did not gain 3 republican tradition");
			// The AI's test (FUN_1400bea40): republican tradition below 90, legitimacy below 80, never meritocracy alone.
			expect(preview_ai_wants_strengthen_government(catalog, c), "an AI republic at 3 republican tradition would not strengthen");
			c.republican_tradition = 90;
			expect(!preview_ai_wants_strengthen_government(catalog, c), "an AI republic at 90 republican tradition would strengthen");
			c.gov_republic = false;
			c.gov_meritocracy = true;
			c.meritocracy = 0;
			expect(!preview_ai_wants_strengthen_government(catalog, c), "an AI meritocracy would strengthen");
			c.gov_monarchy = true;
			c.legitimacy = 79;
			expect(preview_ai_wants_strengthen_government(catalog, c), "an AI monarchy at 79 legitimacy would not strengthen");
		}
		// Raising the government rank (FUN_1403167b0 / FUN_140317620 / executor FUN_1402bac00 / FUN_140317110).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			catalog.province_profiles.resize(3);
			auto& c = catalog.countries[1];
			c.owned = 1;
			c.rank = 1;
			c.capital = 1;
			c.total_development = 299;
			c.prestige = 60;
			catalog.rank_modifiers[1] = {{"diplomats", 0.0}};
			catalog.rank_modifiers[2] = {{"global_unrest", -1.0}};
			c.start_modifiers["global_unrest"] = 0;
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)) == "CANNOT_UPGRADE_RANK_NEED_DEVELOPMENT", "a duchy under 300 development could rise");
			c.total_development = 300;
			catalog.province_profiles[1].hre = true;
			catalog.countries[2].owned = 1;
			catalog.countries[2].is_emperor = true;
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)) == "CANNOT_UPGRADE_RANK_HRE", "an Empire member could rise above HRE_MAX_RANK");
			c.is_elector = true;
			expect(preview_upgrade_rank(catalog, 1) && c.rank == 2 && c.prestige == 100 && c.start_modifiers["global_unrest"] == -1.0,
				"an elector at 300 development and 60 prestige did not become a kingdom with +50 prestige and rank 2's modifiers");
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)) == "CANNOT_UPGRADE_RANK_HRE_ELECTOR", "an elector could rise above kingdom");
			c.is_elector = false;
			catalog.province_profiles[1].hre = false;
			c.total_development = 999;
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)) == "CANNOT_UPGRADE_RANK_NEED_DEVELOPMENT", "a kingdom under 1000 development could rise");
			catalog.defines.values["NCountry.MIN_DEVELOPMENT_FOR_GOV_RANK_3"] = 900; // a mod's requirement
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)).empty(), "a mod's development requirement was not used");
			catalog.defines.values["NCountry.MAX_GOV_RANK"] = 2;
			expect(std::string(preview_rank_upgrade_refusal(catalog, 1)) == "CANNOT_UPGRADE_RANK_MAX_RANK", "a country could rise above MAX_GOV_RANK");
		}
		// An occupied province's trade power counts for its controller, with its mercantilism, and occupied's -0.5 added
		// (Harbor #275: KAZ, mercantilism 9, occupying PRM's capital Perm, dev 8 and centre 1: 6.6 x 0.68 = 4.488).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].mercantilism = 10; catalog.countries[2].mercantilism = 9;
			catalog.countries[1].capital = 1;
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].local_autonomy = 9.6;
			catalog.owners = {0, 1};
			catalog.controllers = {0, 2};
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].kind = preview_province_kind::land;
			catalog.province_profiles[1].development = {3, 3, 2};
			catalog.province_profiles[1].center_of_trade = 1;
			expect(preview_trade_power_holder(catalog, 1) == 2 && std::abs(preview_province_trade_power(catalog, 1) - 4.488) < 1e-9,
				"an occupied province's trade power is not its controller's x 0.5");
			catalog.controllers[1] = 1;
			expect(preview_trade_power_holder(catalog, 1) == 1 && std::abs(preview_province_trade_power(catalog, 1) - 7.92) < 1e-9, "the owner's province trade power changed");
			// Besieged (Harbor #277/#278): under_siege's -0.25 added, 6.6 x (1.2 - 0.25).
			catalog.sieges.push_back({});
			catalog.sieges.back().province = 1;
			expect(std::abs(preview_province_trade_power(catalog, 1) - 6.6 * 0.95) < 1e-9, "a besieged province does not lose 0.25 x its base trade power");
			// Blockaded as well: blockaded's -1 added too, 1.2 - 0.25 - 1 < 0, so nothing.
			catalog.province_blockaded.assign(2, false);
			catalog.province_blockaded[1] = true;
			expect(preview_province_trade_power(catalog, 1) == 0.0, "a besieged, blockaded province kept trade power");
			catalog.sieges.clear();
			expect(std::abs(preview_province_trade_power(catalog, 1) - 6.6 * 0.2) < 1e-9, "a blockaded province does not lose its whole base trade power");
		}
		// The AI makes a state of a cored territory while it has governing capacity for it (FUN_1400a63c0).
		for(const double capacity : {1000.0, 15.0}) {
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = 1;
			catalog.countries[1].capital = 1;
			catalog.countries[1].start_modifiers["governing_capacity"] = capacity;
			catalog.owners = {0, 1, 1, 1};
			catalog.province_profiles.resize(4);
			for(size_t p = 1; p < 4; ++p) {
				auto& pp = catalog.province_profiles[p];
				pp.kind = preview_province_kind::land;
				pp.area_key = p == 1 ? "home" : "taken";
				pp.development = {4, 4, 2};
				pp.core_countries = {1};
			}
			catalog.states["home|1"] = true;
			// Another human seat (catalog.humans) is skipped like the player.
			catalog.humans = {0, 1};
			expect(preview_human(catalog, 1, 0) && !preview_human(catalog, 0, 0) && !preview_ai_make_states(catalog, 0), "the AI made a state for a human seat");
			catalog.humans.clear();
			preview_ai_make_states(catalog, 0);
			expect(catalog.states.contains("taken|1") == (capacity > 100), "the AI's state making ignores the governing capacity or skips a cored territory");
		}
		// Territory autonomy floor (territory_core / territory_non_core min_local_autonomy; a modded 70 / 80 here).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.owners = {0, 1, 1, 1};
			catalog.province_profiles.resize(4);
			catalog.province_profiles[1].area_key = "home"; catalog.province_profiles[1].local_autonomy = 10;
			catalog.province_profiles[2].area_key = "taken"; catalog.province_profiles[2].local_autonomy = 9.6;
			catalog.province_profiles[3].area_key = "taken"; catalog.province_profiles[3].core_countries = {1};
			catalog.territory_core_min_autonomy = 70; catalog.territory_non_core_min_autonomy = 80;
			expect(preview_effective_autonomy(catalog, 2) == 9.6, "a territory floor applied before the start's states");
			catalog.states["home|1"] = true;
			expect(preview_effective_autonomy(catalog, 1) == 10 && preview_effective_autonomy(catalog, 2) == 80 && preview_effective_autonomy(catalog, 3) == 70,
				"territory autonomy is not max(local, min_local_autonomy of territory_core / territory_non_core)");
		}
		// Prosperity (FUN_140abbf00): a d20 under ADM + DIP + MIL grows a state with stability >= 1 and no devastation by
		// PROSPERITY_INCREASE_SIZE plus growth modifiers; devastation declines it by 2; at 100 the prosperity terms apply.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.owners = {0, 1, 1, 1};
			catalog.province_profiles.resize(4);
			for(int p = 1; p < 4; ++p) catalog.province_profiles[p].area_key = p < 3 ? "home" : "other";
			catalog.states["home|1"] = true;
			std::mt19937 no_dlc(1);
			preview_prosperity_month(catalog, no_dlc);
			expect(catalog.state_prosperity.empty(), "Prosperity ran without Mandate of Heaven");
			catalog.active_dlcs = {"Mandate of Heaven"};
			auto& k = catalog.countries[1];
			k.ruler = L"r"; k.ruler_skills = {6, 6, 6}; k.stability = 1;
			k.start_modifiers["global_prosperity_growth"] = 1; // 2 a success
			catalog.prosperity_modifiers = {{"local_autonomy", -0.05}, {"local_development_cost", -0.1}};
			catalog.province_profiles[1].local_autonomy = 10;
			std::mt19937 dice(7);
			int months = 0;
			while(catalog.state_prosperity["home|1"] < 100.0 && months < 200) { preview_prosperity_month(catalog, dice); ++months; }
			const double cost = catalog.province_profiles[1].local_development_cost;
			expect(months >= 50 && months < 70 && !catalog.state_prosperity.contains("other|1") && catalog.prosperity_applied[1] && catalog.prosperity_applied[2] &&
				!catalog.prosperity_applied[3] && std::abs(cost + 0.1) < 1e-9 && std::abs(catalog.province_profiles[1].local_autonomy - 9.95) < 1e-9,
				"Prosperity did not grow at 18/20 x 2 a month to 100 and apply its terms to the state only");
			catalog.province_devastation[2] = 5;
			preview_prosperity_month(catalog, dice);
			expect(catalog.state_prosperity["home|1"] == 98.0 && !catalog.prosperity_applied[1] && std::abs(catalog.province_profiles[1].local_development_cost) < 1e-9,
				"Devastation did not decline prosperity by 2 and remove its terms");
			catalog.province_devastation[2] = 0; k.stability = 0.5;
			preview_prosperity_month(catalog, dice);
			expect(catalog.state_prosperity["home|1"] == 98.0, "Prosperity changed with stability between 0 and 1 and no devastation");
			catalog.states.erase("home|1");
			preview_prosperity_month(catalog, dice);
			expect(catalog.state_prosperity.empty(), "A lost state kept its prosperity");
		}
		// Mothball all / activate all forts: only the country's forts, and the counts follow.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.owners = {0, 1, 1, 2, 1};
			catalog.fort_levels = {0, 1, 0, 2, 3};
			preview_set_all_forts_mothballed(catalog, 1, true);
			const auto [forts, mothballed] = preview_fort_counts(catalog, 1);
			expect(forts == 2 && mothballed == 2 && !catalog.fort_mothballed[2] && !catalog.fort_mothballed[3], "mothball all forts touched the wrong provinces");
			preview_set_all_forts_mothballed(catalog, 1, false);
			expect(preview_fort_counts(catalog, 1).second == 0, "activate all forts left a fort mothballed");
		}
		// Conquest autonomy (FUN_140a020f0 from a peace cession): 50, 40 with a claim, 0 with a core, never lowered.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			for(auto& k : catalog.countries) k.owned = 1;
			catalog.owners = {0, 2, 2, 2, 2};
			catalog.controllers = {0, 1, 1, 1, 1};
			catalog.province_profiles.resize(5);
			catalog.province_profiles[2].claim_countries = {1};
			catalog.province_profiles[3].core_countries = {1};
			catalog.province_profiles[4].local_autonomy = 75;
			catalog.wars.resize(1);
			catalog.wars[0].attackers = {1}; catalog.wars[0].defenders = {2};
			double taken = 0;
			const std::vector<uint16_t> chosen{1, 2, 3, 4};
			preview_enforce_peace(catalog, 0, true, &taken, &chosen, 1000.0);
			auto const& pp = catalog.province_profiles;
			expect(catalog.owners[1] == 1 && pp[1].local_autonomy == 50 && pp[2].local_autonomy == 40 && pp[3].local_autonomy == 0 && pp[4].local_autonomy == 75,
				"conquest autonomy is not 50 / 40 with a claim / 0 with a core, or lowered a higher autonomy");
		}
		// Debase currency (FUN_1405d4900 / FUN_14033e360 / FUN_1403f6e60): 5 charges stored, each the whole loan size and
		// +2 corruption; at most ceil((90 - corruption) / 2) + 1 at once; refused above 90 corruption.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.owners = {0, 1};
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].development = {10, 10, 10}; // loan size 6 x 0.085 x 30 = 15.3
			auto& c = catalog.countries[1];
			expect(preview_debase_charges(catalog, c) == 5 && preview_can_debase(catalog, c) && preview_debase_amount(catalog, 1) == 15, "debase: 5 charges of 15 ducats");
			expect(preview_debase_currency(catalog, 1, 2) && c.military.treasury == 30 && c.corruption == 4 && c.debase_months == 24 && preview_debase_charges(catalog, c) == 3,
				"debasing twice did not give 30 ducats and 4 corruption, or did not use two charges");
			c.corruption = 87.5;
			expect(preview_debase_most(catalog, c) == 3, "the most charges at 87.5 corruption is not ceil(2.5 / 2) + 1");
			c.corruption = 90.5;
			expect(!preview_can_debase(catalog, c) && !preview_debase_currency(catalog, 1, 1), "debased above DEBASE_MAX_CORRUPTION");
			// Declaring bankruptcy (FUN_14033b600): needs a loan, then not again within BANKRUPTCY_DURATION years.
			expect(preview_bankruptcy_check(catalog, 1) == "VOLUNTEER_BANKRUPT_NO_LOANS", "bankruptcy allowed without loans");
			c.military.loans.push_back({100, 4, 60});
			expect(preview_bankruptcy_check(catalog, 1) == "VOLUNTEER_BANKRUPT", "bankruptcy refused with a loan");
			preview_go_bankrupt(catalog, 1);
			c.military.loans.push_back({100, 4, 60});
			expect(c.last_bankruptcy == int(catalog.today) && preview_bankruptcy_check(catalog, 1) == "VOLUNTEER_BANKRUPT_IN_BANKRUPT", "bankrupt twice within the duration");
		}
		// War taxes (FUN_14033ce70 / FUN_140384a60 / FUN_1402f36c0): PS_RAISE_WAR_TAXES x (1 + war_taxes_cost_modifier)
		// military power a month while raised and at war, the war_taxes static then, stopped below 1 power.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(3);
			catalog.management.resize(3);
			catalog.named_modifiers["war_taxes"] = {{"land_maintenance_modifier", -0.15}};
			auto& c = catalog.countries[1];
			c.owned = true;
			c.economy.known = true;
			c.military.power = {50, 50, 50};
			c.start_modifiers["war_taxes_cost_modifier"] = 0.5;
			expect(preview_war_taxes_cost(catalog, c) == 3, "war taxes cost is not PS_RAISE_WAR_TAXES x (1 + war_taxes_cost_modifier)");
			preview_set_war_taxes(catalog, 1, true);
			expect(c.war_taxes && !preview_has_country_modifier(c, "war_taxes") && preview_war_taxes_upkeep(catalog, 1, 2) == 0, "war taxes applied at peace");
			catalog.wars.push_back({});
			catalog.wars.back().attackers = {1};
			catalog.wars.back().defenders = {2};
			preview_set_war_taxes(catalog, 1, true);
			expect(preview_has_country_modifier(c, "war_taxes") && preview_war_taxes_upkeep(catalog, 1, 2) == 3 && preview_war_taxes_upkeep(catalog, 1, 0) == 0,
				"war taxes at war: no modifier or no military power cost");
			c.military.power[2] = 0.5;
			preview_advance_military_month(catalog);
			expect(!c.war_taxes && !preview_has_country_modifier(c, "war_taxes"), "war taxes did not stop without military power");
		}
		// Ruler and heir as generals (FUN_140307600 / FUN_140307910 / FUN_140a51370): tradition = mil x 7 + half the army
		// tradition; the general leaves with the person, and the heir's becomes the ruler's at the crowning.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.management.resize(2);
			auto& c = catalog.countries[1];
			c.ruler = L"Rex";
			c.ruler_skills = {3, 3, 5};
			c.heir = L"Puer";
			c.heir_skills = {1, 1, 2};
			c.heir_birth = -20 * 365;
			c.military.army_tradition = 20;
			expect(preview_monarch_general_power(c, false) == 45000, "ruler general tradition is not mil x 7 + tradition / 2");
			expect(preview_convert_monarch_to_general(catalog, 1, false) && c.ruler_leader && catalog.management[1].roster.back().person == 1, "the ruler did not become a general");
			expect(preview_monarch_general_refusal(catalog, 1, false) == "CONVERT_RULER_NOT_POSSIBLE_IRO", "the ruler converted twice");
			expect(preview_convert_monarch_to_general(catalog, 1, true) && preview_monarch_general_refusal(catalog, 1, true) == "CONVHEIR_ALREADY", "the heir did not become a general");
			preview_kill_ruler(catalog, 1, nullptr);
			auto const& roster = catalog.management[1].roster;
			expect(roster[0].death <= catalog.start_days + int(catalog.today) && roster[1].person == 1 && roster[1].death == INT_MAX && c.ruler == L"Puer" && c.ruler_leader,
				"the dead ruler's general stayed, or the crowned heir's general did not become the ruler's");
		}
		// War losses (Harbor #206): per participant, attackers then defenders, 7 kinds x (battle, attrition, captured).
		{
			preview_catalog catalog;
			catalog.countries.resize(5);
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "cavalry";
			catalog.unit_types[1].kind = "light_ship";
			preview_catalog::war w1, w2;
			w1.attackers = {1, 3}; w1.defenders = {2};
			w2.attackers = {4}; w2.defenders = {1};
			catalog.wars = {w1, w2};
			preview_war_record_loss(catalog, 1, 4, preview_loss_slot(catalog, 0), 250.0);   // battle vs 4: the second war
			preview_war_record_loss(catalog, 1, 0, preview_loss_slot(catalog, 0) + 1, 10.0); // attrition: the oldest war
			preview_war_record_loss(catalog, 2, 1, preview_loss_slot(catalog, 1) + 2, 1.0);  // a captured light ship
			auto const& p1 = catalog.wars[0].participants;
			expect(p1.size() == 3 && p1[0].country == 1 && p1[1].country == 3 && p1[2].country == 2 && p1[0].losses[4] == 10.0 && p1[2].losses[14] == 1.0 &&
				catalog.wars[1].participants.size() == 2 && catalog.wars[1].participants[1].losses[3] == 250.0, "war losses: slots, order or war choice");
		}
		// Detach damaged (FUN_140345420 / FUN_140d63300): regiments below full strength form a new unit.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			preview_army a;
			a.owner = 1;
			a.units = {{0, 1.f, 1.f}, {0, .6f, 1.f}, {0, 1.f, 1.f}, {0, .9f, 1.f}};
			catalog.armies = {a};
			const size_t made = preview_detach_damaged(catalog, 0);
			expect(made == 1 && catalog.armies[0].units.size() == 2 && catalog.armies[1].units.size() == 2 && catalog.armies[1].units[0].strength == .6f,
				"detach damaged: the damaged regiments did not form a new unit in order");
			expect(preview_detach_damaged_refusal(catalog, 0) == "NONE_DAMAGED" && preview_detach_damaged(catalog, 1) == 1 && catalog.armies.size() == 2,
				"detach damaged: a full unit was allowed, or an all-damaged unit split");
		}
		// Merging (FUN_140d60d10 / FUN_140d60020): the lowest slot keeps the units; the better-weighted leader stays.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			preview_army a, b, c, away;
			a.owner = b.owner = away.owner = 1;
			c.owner = 2;
			a.location = b.location = c.location = 1;
			away.location = 2;
			a.units = {{0, 1.f, 1.f}};
			b.units = {{0, 1.f, 1.f}, {0, 1.f, 1.f}};
			c.units = away.units = {{0, 1.f, 1.f}};
			a.general = L"A"; a.general_pips = {3, 3, 0, 0}; // land weight 6
			b.general = L"B"; b.general_pips = {0, 0, 2, 2}; // land weight 8
			catalog.armies = {a, b, c, away};
			expect(preview_merge_refusal(catalog, {0}) == "NO_REORGANISE_SINGLE_UNIT" && preview_merge_refusal(catalog, {0, 2}) == "NO_MERGE_UNITS_OF_DIFFERENT_COUNTRIES" &&
				preview_merge_refusal(catalog, {0, 3}) == "NO_REORGANISE_UNITS_DIFFERENT_LOCATION", "merge refusals");
			catalog.armies[2].attached_to = 1;
			catalog.armies[2].owner = 1;
			expect(preview_merge_armies(catalog, {1, 0}) == 0 && catalog.armies[0].units.size() == 3 && catalog.armies[1].units.empty() && catalog.armies[0].general == L"B",
				"merge: the first slot keeps all regiments and the heavier-weighted general");
			expect(catalog.armies[2].attached_to == 0, "a unit attached to a merged army did not move to the kept one");
		}
		// Consolidate regiments (FUN_1401a5610 check, FUN_140d691f0 merge, FUN_140adde10 morale by men).
		{
			preview_catalog catalog;
			catalog.unit_types.resize(2);
			catalog.unit_types[0].kind = "infantry";
			catalog.unit_types[1].kind = "cavalry";
			preview_army a;
			a.owner = 1;
			a.units = {{0, .6f, 2.f}, {1, .5f, 1.f}, {0, .7f, 1.f}, {0, 1.f, 3.f}, {0, .5f, 3.f}};
			catalog.armies.push_back(a);
			expect(preview_consolidate_refusal(catalog, 0).empty() && preview_consolidate(catalog, 0), "two under-strength infantry could not consolidate");
			auto const& u = catalog.armies[0].units;
			// 600 + 400 of the 700 (morale (600 x 2 + 400 x 1) / 1000 = 1.6); the 300 left + 500 make 800 (morale 2.25).
			expect(u.size() == 4 && std::lround(u[0].strength * 1000) == 1000 && std::abs(u[0].morale - 1.6f) < 1e-4f &&
				std::lround(u[2].strength * 1000) == 800 && std::abs(u[2].morale - 2.25f) < 1e-4f && u[1].type == 1 && u[3].strength == 1.f,
				"consolidation did not move men in order and average morale by men");
			expect(preview_consolidate_refusal(catalog, 0) == "CANNOT_CONSOLIDATE_FULL_STRENGTH", "one under-strength regiment per kind could still consolidate");
			catalog.armies[0].state = preview_army::activity::fighting;
			expect(preview_consolidate_refusal(catalog, 0) == "EStopMissionReason_InCombat", "an army in combat could consolidate");
		}
		// Leader death (FUN_140868e80, daily from FUN_1402ee280): no roll under 5 working years; the chance grows with
		// (years - 20) / LEADER_WORK_YEARS_DEATH_FACTOR; a recorded death date removes the general from its army.
		{
			const auto run = [&](double factor, int activation_year, int days) {
				preview_catalog catalog;
				catalog.defines = vanilla_defines;
				catalog.defines.values["NMilitary.LEADER_WORK_YEARS_DEATH_FACTOR"] = factor;
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				catalog.management.resize(2);
				catalog.start_days = 1444 * 365;
				for(int n = 0; n < 200; ++n)
					catalog.management[1].roster.push_back({uint32_t(n + 1), 1, L"x", {}, activation_year * 365, INT_MAX});
				catalog.management[1].leader_frames.assign(200, {1, 1, 1, 1, 1});
				catalog.management[1].leaders.assign(200, L"x");
				int dead = 0;
				for(int d = 0; d < days; ++d) { catalog.today = preview_day(d); preview_advance_leaders(catalog); }
				for(auto const& r : catalog.management[1].roster) dead += r.death != INT_MAX;
				return dead;
			};
			expect(run(2, 1441, 365) == 0, "a leader under 5 working years died");
			const int old = run(2, 1364, 365), older_factor = run(20, 1364, 365); // 80 years: chance 31 a day vs 4
			// 31 / 18250 a day is 46% over a year (about 92 of 200); 4 / 18250 is 7.7% (about 15).
			expect(old > 70 && old < 115 && older_factor > 5 && older_factor < 30,
				(std::string("old leaders did not die as often as (years - 20) / factor gives: ") + std::to_string(old) + " and " + std::to_string(older_factor)).c_str());
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.management.resize(2);
			catalog.start_days = 1444 * 365;
			catalog.management[1].roster.push_back({1, 1, L"y", {}, 1443 * 365, 1444 * 365 + 3});
			catalog.management[1].leader_frames.assign(1, {1, 2, 2, 2, 2});
			catalog.management[1].leaders.assign(1, L"General \u00b7 y");
			preview_army a;
			a.owner = 1; a.units.push_back(preview_regiment{}); a.general = L"y"; a.leader = 0;
			catalog.armies.push_back(a);
			for(int d = 0; d < 3; ++d) { catalog.today = preview_day(d); preview_advance_leaders(catalog); }
			expect(catalog.armies[0].leader == 0, "a general died before its death date");
			catalog.today = 3;
			preview_advance_leaders(catalog);
			expect(catalog.armies[0].leader == -1 && catalog.armies[0].general.empty(), "a general outlived its recorded death date");
		}
		// Split in half (FUN_14147fa70, FUN_140d63920, FUN_140d63700): ceil(n / 2) leave, shared per kind (floor of the
		// ratio, the shortfall to infantry first), the first of each kind in army order; refused in combat or retreating.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.countries[1].army_names = {L"First", L"Second"};
			catalog.unit_types.resize(3);
			catalog.unit_types[0].kind = "infantry"; catalog.unit_types[1].kind = "cavalry"; catalog.unit_types[2].kind = "artillery";
			preview_army a;
			a.owner = 1; a.location = 5; a.name = L"First"; a.general = L"G";
			// 5 infantry, 3 cavalry, 1 artillery, interleaved: n = 9, take 5, ratio 0.555 -> 2 / 1 / 0, shortfall 2 to infantry.
			for(const int t : {0, 1, 0, 2, 1, 0, 0, 1, 0}) { preview_regiment r{}; r.type = uint16_t(t); r.home = uint16_t(a.units.size()); a.units.push_back(r); }
			catalog.armies.push_back(a);
			const auto half = preview_split_army(catalog, 0);
			expect(half == 1, "the split made no new army");
			if(half == 1) {
				auto const& h = catalog.armies[1];
				auto const& o = catalog.armies[0];
				int inf = 0, cav = 0, art = 0;
				for(auto const& r : h.units) (r.type == 0 ? inf : r.type == 1 ? cav : art)++;
				expect(h.units.size() == 5 && inf == 4 && cav == 1 && art == 0 && o.units.size() == 4, "the split did not share the regiments as FUN_140d63920");
				expect(h.units[0].home == 0 && h.units[1].home == 1 && h.units[2].home == 2 && h.units[3].home == 5 && h.units[4].home == 6,
					"the split did not take the first regiments of each kind");
				expect(h.name == L"Second" && h.location == 5 && h.general.empty() && o.general == L"G", "the new half's name, place or general is wrong");
			}
			catalog.armies[0].state = preview_army::activity::retreating;
			expect(preview_split_refusal(catalog, 0) == "NO_REORGANISE_UNIT_RETREATING" && preview_split_army(catalog, 0) == SIZE_MAX, "a retreating army split");
			catalog.armies[0].state = preview_army::activity::idle;
			catalog.armies[0].battle = 0;
			expect(preview_split_refusal(catalog, 0) == "NO_REORGANISE_UNIT_IN_COMBAT", "an army in battle could split");
			catalog.armies[0].battle = UINT_MAX;
			catalog.armies[0].units.resize(1);
			expect(!preview_split_refusal(catalog, 0).empty(), "a one-regiment army could split");
		}
		// Detach for siege (FUN_140345c60, FUN_140d65570, FUN_140a1edf0): a level-2 fort needs 2,000 x 3 men; infantry in
		// order up to that, then one artillery regiment; refused without a siege or without a regiment to spare.
		{
			const auto setup = [](preview_catalog& catalog, std::initializer_list<int> types) {
				catalog.countries.resize(3);
				catalog.countries[1].owned = catalog.countries[2].owned = true;
				catalog.unit_types.resize(3);
				catalog.unit_types[0].kind = "infantry"; catalog.unit_types[1].kind = "cavalry"; catalog.unit_types[2].kind = "artillery";
				catalog.province_profiles.resize(6);
				catalog.province_profiles[5].fort_level = 2;
				catalog.controllers.assign(6, 2u);
				preview_army a;
				a.owner = 1; a.location = 5;
				for(const int t : types) { preview_regiment r{}; r.type = uint16_t(t); r.home = uint16_t(a.units.size()); a.units.push_back(r); }
				catalog.armies.push_back(a);
			};
			{
				preview_catalog catalog;
				setup(catalog, {2, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 2});
				expect(preview_detach_siege_refusal(catalog, 0) == "DETSIEG_NOSIEGE", "a detachment for siege was allowed without a siege");
				catalog.sieges.push_back({5, 1});
				expect(preview_siege_force_thousands(catalog, catalog.sim_rules, 5) == 6, "a level-2 fort did not need 6,000 men");
				const auto part = preview_detach_siege(catalog, 0);
				expect(part == 1, "no siege detachment was made");
				if(part == 1) {
					auto const& d = catalog.armies[1].units;
					std::vector<uint16_t> homes;
					for(auto const& r : d) homes.push_back(r.home);
					expect(homes == std::vector<uint16_t>{1, 2, 4, 5, 6, 7, 0} && catalog.armies[0].units.size() == 5,
						"the siege detachment did not take six infantry in order and the first artillery");
				}
			}
			{
				preview_catalog catalog;
				setup(catalog, {0, 0, 0, 0, 0, 0});
				catalog.sieges.push_back({5, 1});
				expect(preview_detach_siege_refusal(catalog, 0) == "DETSIEG_NOTENOUGH", "an army with no regiment to spare detached for siege");
				catalog.sim_rules.siege_force_needed = 1; // a mod's SIEGE_FORCE_NEEDED_MULTIPLIER
				expect(preview_siege_force_thousands(catalog, catalog.sim_rules, 5) == 2 && preview_detach_siege(catalog, 0) == 1 &&
					catalog.armies[1].units.size() == 2, "a mod's siege force multiplier was not used");
			}
		}
		// Factions at the start: the Emperor of China keeps its celestial factions without Mandate of Heaven (the 1445
		// save) and starts without them with it (common/factions/00_factions.txt); other countries keep theirs either way.
		for(const bool mandate : {false, true}) {
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(unsigned id = 1; id < 3; ++id) {
				auto& c = catalog.countries[id];
				c.owned = true;
				c.reform_keys = {id == 1 ? "celestial_empire" : "merchants_reform"};
				c.start_facts["is_emperor_of_china"] = id == 1 ? "yes" : "no";
			}
			catalog.reform_data_by_key["celestial_empire"].attributes = {"faction:temples", "faction:enuchs", "faction:bureaucrats"};
			catalog.reform_data_by_key["merchants_reform"].attributes = {"faction:mr_aristocrats", "faction:mr_traders"};
			if(mandate) catalog.active_dlcs.push_back("Mandate of Heaven");
			preview_start_factions(catalog);
			expect(catalog.countries[1].factions.size() == (mandate ? 0u : 3u) && catalog.countries[2].factions.size() == 2,
				mandate ? "the Emperor of China kept factions with Mandate of Heaven" : "the Emperor of China lost its factions without Mandate of Heaven");
		}
		// Recruiting a general (FUN_14086c1a0, FUN_140863420, FUN_140863210): 0 tradition rolls 1 to 6 pips, 100 tradition
		// 7 to 18 before each skill's cap of 6; siege gets a remaining pip 1 time in 10; the cost is PS_BUY_GENERAL military power.
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			auto& k = catalog.countries[1];
			k.owned = true;
			std::mt19937 random(5);
			int low_min = 99, low_max = 0;
			for(int n = 0; n < 400; ++n) {
				const auto p = preview_roll_general_pips(catalog, k, random);
				const int sum = p[0] + p[1] + p[2] + p[3];
				low_min = std::min(low_min, sum); low_max = std::max(low_max, sum);
			}
			expect(low_min == 1 && low_max == 6, "a general at 0 army tradition did not roll 1 to 6 pips");
			k.military.army_tradition = 100;
			int high_max = 0, siege = 0, fire = 0, over_cap = 0;
			for(int n = 0; n < 400; ++n) {
				const auto p = preview_roll_general_pips(catalog, k, random);
				high_max = std::max(high_max, p[0] + p[1] + p[2] + p[3]);
				siege += p[3]; fire += p[0];
				for(const int v : p) over_cap += v > 6;
			}
			expect(high_max >= 15 && high_max <= 18 && over_cap == 0 && siege < fire, "a general at 100 army tradition rolled outside eu4.exe's range");
			catalog.management.resize(2);
			k.military.power[2] = 60;
			expect(preview_recruit_general_cost(catalog, k) == 50 && preview_recruit_general(catalog, 1) && k.military.power[2] == 10 &&
				catalog.management[1].leader_frames.size() == 1 && catalog.management[1].leader_frames[0][0] == 1,
				"recruiting a general did not take 50 military power and add a general");
			expect(!preview_recruit_general(catalog, 1), "a general was recruited without the power");
			catalog.start_days = 1444 * 365;
			catalog.today = 40;
			k.military.power[2] = 60;
			expect(preview_recruit_general(catalog, 1) && catalog.management[1].roster.size() == 2 && catalog.management[1].roster[1].recruited == 1444 * 365 + 40 &&
				catalog.management[1].roster[1].id != catalog.management[1].roster[0].id && catalog.management[1].roster[1].death == INT_MAX,
				"a recruited general's registry entry lacks its own id or recruitment day");
			catalog.defines.values["NCountry.PS_BUY_GENERAL"] = 5; // a mod's cost
			expect(preview_recruit_general_cost(catalog, k) == 5 && preview_recruit_general(catalog, 1), "a mod's general cost was not used");
		}
		// Promoting and demoting cultures (FUN_1402fae60 / FUN_1402fb700, effects FUN_14094fcb0 cases 0x21 / 0x22).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			auto& k = catalog.countries[1];
			k.owned = true;
			k.culture_key = "english";
			k.start_modifiers["num_accepted_cultures"] = 1;
			k.military.power[1] = 150;
			catalog.owners = {0, 1, 1, 1};
			catalog.province_profiles.resize(4);
			catalog.province_local_unrest.assign(4, 0.0);
			for(size_t q = 1; q < 4; ++q) {
				catalog.province_profiles[q].kind = preview_province_kind::land;
				catalog.province_profiles[q].culture_key = "welsh";
				catalog.province_profiles[q].area_key = q < 3 ? "wales_area" : "far_area";
				catalog.province_profiles[q].development = {3, 3, 3};
			}
			catalog.named_modifiers["accepted_culture_demoted"] = {{"local_unrest", 5}};
			catalog.states["wales_area|1"] = true;
			// 18 development in states (the third province is outside one): below CULTURE_MIN_DEVELOPMENT_TO_PROMOTE (20).
			expect(preview_promote_culture_refusal(catalog, 1, "welsh") == "ADD_ACC_CULTURE_TOO_WEAK", "a culture with 18 state development could be promoted");
			catalog.province_profiles[1].development = {5, 3, 3};
			expect(preview_promote_culture(catalog, 1, "welsh") && k.military.power[1] == 50 && preview_culture_accepted(k, "welsh"),
				"promoting cost other than 100 diplomatic power or did not accept the culture");
			k.military.power[1] = 150;
			expect(preview_promote_culture_refusal(catalog, 1, "breton") == "NO_COUNTRY" || preview_promote_culture_refusal(catalog, 1, "breton") == "ADD_ACC_CULTURE_TOO_WEAK", "an absent culture could be promoted");
			catalog.province_profiles[3].area_key = "wales_area";
			catalog.province_profiles[3].culture_key = "cornish";
			catalog.province_profiles[3].development = {10, 10, 10};
			expect(preview_promote_culture_refusal(catalog, 1, "cornish") == "ADD_ACC_CULTURE_TOO_MANY", "a culture was promoted past num_accepted_cultures");
			catalog.today = 100;
			expect(preview_demote_culture(catalog, 1, "welsh") && k.military.power[1] == 140 && !preview_culture_accepted(k, "welsh") &&
				catalog.province_local_unrest[1] == 5 && catalog.province_local_unrest[2] == 5 && catalog.province_local_unrest[3] == 0 &&
				catalog.province_profiles[1].event_modifiers.size() == 1 && catalog.province_profiles[1].event_modifiers[0].until == 100 + 5 * 360,
				"demoting did not cost 10, or did not give the culture's provinces +5 unrest for 5 x 360 days");
			expect(preview_demote_culture_refusal(catalog, 1, "english") == "NO_COUNTRY", "the primary culture could be demoted");
			// A mod's values.
			catalog.defines.values["NCountry.PS_ADD_ACCEPTED_CULTURE"] = 40;
			k.start_modifiers["promote_culture_cost"] = -.5;
			expect(preview_culture_change_cost(catalog, k, true) == 20, "a mod's promote cost or promote_culture_cost was not used");
			// The add_accepted_culture / remove_accepted_culture effects.
			preview_set_culture_accepted(catalog, 1, "cornish", true);
			expect(preview_culture_accepted(k, "cornish"), "add_accepted_culture did not accept the culture");
			preview_set_culture_accepted(catalog, 1, "cornish", false);
			expect(!preview_culture_accepted(k, "cornish"), "remove_accepted_culture did not remove the culture");
		}
		// Changing the primary culture (FUN_1402fa1f0 check, FUN_14094fcb0 case 0x20 effect).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.culture_groups = {{"english", "british"}, {"welsh", "british"}, {"breton", "french"}};
			auto& k = catalog.countries[1];
			k.owned = true;
			k.culture_key = "english";
			k.culture_group_key = "british";
			k.accepted_culture_keys = {};
			k.military.power[1] = 150;
			catalog.owners = {0, 1, 1, 1};
			catalog.province_profiles.resize(4);
			const std::array<std::string, 4> cultures{"", "welsh", "english", "breton"};
			for(size_t q = 1; q < 4; ++q) {
				catalog.province_profiles[q].kind = preview_province_kind::land;
				catalog.province_profiles[q].culture_key = cultures[q];
				catalog.province_profiles[q].area_key = "a";
				catalog.province_profiles[q].development = {3, 3, 3};
			}
			catalog.states["a|1"] = true;
			expect(preview_primary_culture_refusal(catalog, 1, "breton") == "SET_PRIMARY_CULTURE_WRONG_TYPE", "a culture of another group could become primary");
			expect(preview_primary_culture_refusal(catalog, 1, "welsh") == "SET_PRIMARY_CULTURE_TOO_WEAK", "a third of the development was enough for a primary culture");
			catalog.province_profiles[1].development = {10, 10, 10};
			expect(preview_set_primary_culture(catalog, 1, "welsh") && k.culture_key == "welsh" && k.military.power[1] == 50 &&
				preview_culture_accepted(k, "english") && std::ranges::find(k.accepted_culture_keys, std::string("welsh")) == k.accepted_culture_keys.end(),
				"the primary culture change did not cost 100, make welsh primary and accept english");
			// The restore path (Harbor #284): the same state change with no cost and no checks (english is too weak here).
			preview_apply_primary_culture(catalog, 1, "english");
			expect(k.culture_key == "english" && k.military.power[1] == 50 && preview_culture_accepted(k, "welsh") &&
				!k.accepted_cultures.empty() && k.accepted_cultures.front().key == "english", "preview_apply_primary_culture did not switch the primary without its cost");
			catalog.defines.values["NCountry.PS_SET_PRIMARY_CULTURE"] = 30; // a mod's cost
			expect(preview_primary_culture_cost(catalog, k) == 30, "a mod's primary culture cost was not used");
		}
		// Admirals, conquistadors and explorers (FUN_14086c1a0 cost types 4-6 and power kind, FUN_140863420 naval pips).
		{
			preview_catalog catalog;
			catalog.defines = vanilla_defines;
			catalog.countries.resize(2);
			catalog.management.resize(2);
			auto& k = catalog.countries[1];
			k.owned = true;
			k.military.power = {0, 120, 120};
			expect(!preview_can_recruit_leader(catalog, k, preview_leader_kind::admiral) && !preview_can_recruit_leader(catalog, k, preview_leader_kind::explorer),
				"an admiral without a naval force limit or an explorer without may_explore could be recruited");
			k.economy.naval_force_limit = 3;
			k.start_modifiers["may_explore"] = 1;
			k.start_modifiers["admiral_cost"] = -.2;
			expect(preview_recruit_leader_cost(catalog, k, preview_leader_kind::admiral) == 40 && preview_recruit_leader_cost(catalog, k, preview_leader_kind::explorer) == 50,
				"admiral_cost was not applied to admirals only");
			expect(preview_recruit_leader(catalog, 1, preview_leader_kind::admiral) && k.military.power[1] == 80 && k.military.power[2] == 120 &&
				catalog.management[1].leader_frames.back()[0] == 2, "an admiral did not cost diplomatic power or get the admiral frame");
			expect(preview_recruit_leader(catalog, 1, preview_leader_kind::conquistador) && k.military.power[2] == 70 && catalog.management[1].leader_frames.back()[0] == 3,
				"a conquistador did not cost military power");
			expect(preview_recruit_leader(catalog, 1, preview_leader_kind::explorer) && k.military.power[1] == 30 && catalog.management[1].leader_frames.back()[0] == 4,
				"an explorer did not cost diplomatic power");
			// Naval pips: navy tradition, not army tradition; leader_naval_fire, not leader_land_fire.
			k.military.army_tradition = 100;
			k.start_modifiers["leader_naval_fire"] = 2;
			std::mt19937 random(3);
			int most = 0, least_fire = 99;
			for(int n = 0; n < 200; ++n) {
				const auto p = preview_roll_leader_pips(catalog, k, preview_leader_kind::admiral, random);
				most = std::max(most, p[0] + p[1] + p[2] + p[3]);
				least_fire = std::min(least_fire, p[0]);
			}
			expect(most <= 8 && least_fire >= 2, "an admiral's pips used army tradition or ignored leader_naval_fire");
			catalog.defines.values["NCountry.PS_BUY_EXPLORER"] = 10; // a mod's cost
			expect(preview_recruit_leader_cost(catalog, k, preview_leader_kind::explorer) == 10, "a mod's explorer cost was not used");
		}
		// Policies (FUN_140958e10 enact, FUN_1409594d0 repeal, FUN_14095a000 cost): both idea groups full, one per policy,
		// up to the possible number; locked for MINIMUM_POLICY_TIME years; active beyond the free cost POLICY_COST a month.
		{
			const auto setup = [](preview_catalog& catalog, uint8_t full_a, uint8_t full_b) {
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				preview_catalog::idea_group_def a, b; a.key = "a_ideas"; b.key = "b_ideas";
				a.idea_modifiers.resize(7); b.idea_modifiers.resize(7);
				catalog.idea_groups = {a, b};
				catalog.countries[1].idea_choices = {{0, full_a}, {1, full_b}};
				catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
					"p = { potential = { has_idea_group = a_ideas has_idea_group = b_ideas } allow = { full_idea_group = a_ideas full_idea_group = b_ideas } "
					"production_efficiency = 0.2 }")));
				auto const& doc = *catalog.event_documents[0];
				catalog.policies.clear();
				for(int n = 0; n < 3; ++n) {
					preview_catalog::policy_entry e; e.key = "p" + std::to_string(n); e.category = 0;
					auto f = doc.nodes[doc.nodes[0].first_child].first_child;
					e.potential = f; e.allow = doc.nodes[f].next_sibling;
					e.modifiers = {{"production_efficiency", 0.2}};
					catalog.policies.push_back(e);
				}
			};
			auto& defs = vanilla_defines;
			{ preview_catalog catalog; setup(catalog, 7, 6); catalog.defines = defs;
				expect(preview_policy_refusal(catalog, 1, 0, 1444) == "NO_POLICY_AVAILABLE", "a policy whose idea group is not full was allowed"); }
			{ preview_catalog catalog; setup(catalog, 7, 7); catalog.defines = defs;
				auto& k = catalog.countries[1];
				expect(preview_enact_policy(catalog, 1, 0, 1444) && std::abs(k.start_modifiers["production_efficiency"] - 0.2) < 1e-9, "enacting did not apply the modifiers");
				expect(preview_policy_refusal(catalog, 1, 0, 1444) == "ALREADY_HAS_POLICY", "an active policy could be enacted twice");
				{
					const auto doc = mercator::eu4::script::parse("t = { has_active_policy = p0 } u = { has_active_policy = p1 }");
					const preview_trigger_scope scope{&catalog, 1, 1444};
					const auto t = doc.nodes[0].first_child;
					expect(preview_eval_trigger(doc, t, scope) == true && preview_eval_trigger(doc, doc.nodes[t].next_sibling, scope) == false,
						"has_active_policy did not read the active policies");
				}
				expect(preview_policy_cost(catalog.defines, k, 0) == 0, "the first policy is free");
				expect(preview_enact_policy(catalog, 1, 1, 1444) && preview_policy_cost(catalog.defines, k, 0) == 1 && preview_policy_cost(catalog.defines, k, 1) == 0,
					"a second administrative policy costs 1 a month in its category only");
				k.start_modifiers["possible_adm_policy"] = -1;
				expect(preview_policy_refusal(catalog, 1, 2, 1444) == "MAX_POLICIES_ALREADY", "a category at its possible number took another policy");
				catalog.today = 3649;
				expect(!preview_repeal_policy(catalog, 1, 0, 1444), "a policy was repealed within 10 years");
				catalog.today = 3650;
				expect(preview_repeal_policy(catalog, 1, 0, 1444) && std::abs(k.start_modifiers["production_efficiency"] - 0.2) < 1e-9 &&
					k.active_policies.size() == 1, "repealing after 10 years did not remove the policy and its modifiers"); }
			{ preview_catalog catalog; setup(catalog, 7, 7); catalog.defines = mod_defines;
				catalog.defines.values["NCountry.BASE_FREE_POLICIES"] = 0; catalog.defines.values["NCountry.POLICY_COST"] = 3; catalog.defines.values["NCountry.MINIMUM_POLICY_TIME"] = 1;
				preview_enact_policy(catalog, 1, 0, 1444);
				expect(preview_policy_cost(catalog.defines, catalog.countries[1], 0) == 3 && preview_policy_repeal_day(catalog, catalog.countries[1], 0) == 365,
					"a mod's policy defines were not used"); }
		}
		// Disbanding (FUN_1403428c0): refused in battle, in a province an enemy controls, or with an enemy land army in the
		// province or next to it; men return only with may_return_manpower_on_disband, up to the maximum.
		{
			const auto setup = [](preview_catalog& catalog) {
				catalog.countries.resize(3);
				catalog.countries[1].owned = catalog.countries[2].owned = true;
				catalog.province_profiles.resize(4);
				for(auto& p : catalog.province_profiles) p.kind = preview_province_kind::land;
				catalog.owners = catalog.controllers = {0, 1, 1, 2};
				catalog.neighbors = {{}, {2}, {1, 3}, {2}};
				preview_army army; army.owner = 1; army.location = 1;
				army.units = {preview_regiment{}, preview_regiment{}};
				army.units[1].strength = 0.5f;
				catalog.armies = {army};
				catalog.countries[1].military.manpower = 1000;
				catalog.countries[1].economy.max_manpower = 10000;
			};
			const auto at_war = [](preview_catalog& catalog) { preview_catalog::war w; w.attackers = {1}; w.defenders = {2}; catalog.wars = {w}; };
			const auto enemy_at = [](preview_catalog& catalog, uint16_t p) { preview_army e; e.owner = 2; e.location = p; e.units = {preview_regiment{}}; catalog.armies.push_back(e); };
			{ preview_catalog catalog; setup(catalog);
				expect(preview_disband_army(catalog, 0) && catalog.armies[0].units.empty() && catalog.countries[1].military.manpower == 1000,
					"a plain disband removes the units and returns no men"); }
			{ preview_catalog catalog; setup(catalog); catalog.countries[1].start_modifiers["may_return_manpower_on_disband"] = 1;
				expect(preview_disband_army(catalog, 0) && catalog.countries[1].military.manpower == 2500, "may_return_manpower_on_disband returns 1,500 men"); }
			{ preview_catalog catalog; setup(catalog); catalog.countries[1].start_modifiers["may_return_manpower_on_disband"] = 1;
				catalog.countries[1].economy.max_manpower = 1800; preview_disband_army(catalog, 0);
				expect(catalog.countries[1].military.manpower == 1800, "the returned men stop at the maximum manpower"); }
			{ preview_catalog catalog; setup(catalog); catalog.armies[0].battle = 0;
				expect(!preview_disband_army(catalog, 0) && catalog.armies[0].units.size() == 2, "an army in battle was disbanded"); }
			{ preview_catalog catalog; setup(catalog); at_war(catalog); catalog.controllers[1] = 2;
				expect(preview_disband_refusal(catalog, 0) == "IN_ENEMY_TERRITORY", "an army in enemy-controlled land was not refused"); }
			{ preview_catalog catalog; setup(catalog); at_war(catalog); enemy_at(catalog, 2);
				expect(preview_disband_refusal(catalog, 0) == "DISBAND_UNIT_CANT", "an enemy army next door did not block the disband"); }
			{ preview_catalog catalog; setup(catalog); at_war(catalog); enemy_at(catalog, 3);
				expect(preview_disband_refusal(catalog, 0).empty(), "an enemy army two provinces away blocked the disband"); }
			{ preview_catalog catalog; setup(catalog); enemy_at(catalog, 2);
				expect(preview_disband_refusal(catalog, 0).empty(), "a neighbouring army not at war blocked the disband"); }
		}
		// Reducing war exhaustion (power spending 0x16): PS_REDUCE_WAREXHAUSTION x (1 + war_exhaustion_cost) x all_power_cost in
		// diplomatic power, WAREXHAUSTION_REDUCTION off, not below 0; refused without war exhaustion or power. Mod defines apply.
		{
			const auto setup = [](preview_catalog& catalog, double we, double dip) {
				catalog.countries.resize(2);
				auto& k = catalog.countries[1];
				k.owned = true;
				k.war_exhaustion = k.war_exhaustion_applied = we;
				k.military.power = {500, dip, 500};
				catalog.war_exhaustion_modifiers = {{"global_unrest", 1.0}};
				k.start_modifiers["global_unrest"] = we;
			};
			{ preview_catalog catalog; setup(catalog, 5, 100);
				expect(preview_reduce_war_exhaustion(catalog, catalog.countries[1]) && catalog.countries[1].military.power[1] == 25 &&
					catalog.countries[1].war_exhaustion == 3 && catalog.countries[1].start_modifiers["global_unrest"] == 3 &&
					catalog.countries[1].military.power[0] == 500, "war exhaustion 5 -> 3 for 75 diplomatic power, modifier following"); }
			{ preview_catalog catalog; setup(catalog, 1, 100); preview_reduce_war_exhaustion(catalog, catalog.countries[1]);
				expect(catalog.countries[1].war_exhaustion == 0, "war exhaustion stops at 0"); }
			{ preview_catalog catalog; setup(catalog, 0, 100);
				expect(!preview_reduce_war_exhaustion(catalog, catalog.countries[1]) && catalog.countries[1].military.power[1] == 100, "nothing to reduce was paid for"); }
			{ preview_catalog catalog; setup(catalog, 5, 74);
				expect(!preview_reduce_war_exhaustion(catalog, catalog.countries[1]), "74 diplomatic power bought a reduction costing 75"); }
			{ preview_catalog catalog; setup(catalog, 5, 74); catalog.countries[1].start_modifiers["war_exhaustion_cost"] = -0.2;
				expect(preview_reduce_war_exhaustion(catalog, catalog.countries[1]) && catalog.countries[1].military.power[1] == 14, "war_exhaustion_cost -20% makes it 60"); }
			{ preview_catalog catalog; setup(catalog, 9, 100); catalog.defines = mod_defines;
				catalog.defines.values["NCountry.PS_REDUCE_WAREXHAUSTION"] = 40; catalog.defines.values["NCountry.WAREXHAUSTION_REDUCTION"] = 5;
				expect(preview_reduce_war_exhaustion(catalog, catalog.countries[1]) && catalog.countries[1].military.power[1] == 60 &&
					catalog.countries[1].war_exhaustion == 4, "a mod's PS_REDUCE_WAREXHAUSTION and WAREXHAUSTION_REDUCTION were not used"); }
		}
		// define_advisor's religion = event_target:<name> takes the saved province's religion (Harbor #332:
		// CultureandReligionEvents' rising_star_advisor stored the literal target).
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.countries[1].religion_key = "catholic";
			catalog.countries[1].culture_key = "french";
			catalog.province_profiles.resize(3);
			catalog.owners.assign(3, 0);
			catalog.province_profiles[2].religion_key = "sunni";
			catalog.advisor_types.push_back({"trader", 1});
			catalog.event_targets["wrong_religion_province"] = {0u, uint16_t(2)};
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"e = { define_advisor = { type = trader skill = 2 religion = event_target:wrong_religion_province } }")));
			preview_effect_context ctx{&catalog, 1, 0, 1444, &catalog.pending_events};
			preview_run_effects(*catalog.event_documents[0], catalog.event_documents[0]->nodes[0].first_child, ctx);
			auto const& pool = catalog.countries[1].advisor_pool;
			expect(pool.size() == 1 && pool[0].religion == "sunni" && pool[0].culture == "french",
				"define_advisor did not resolve event_target:wrong_religion_province to the province's religion");
			// has_saved_global_event_target (Anbennar's Raj vizier cohesion gate), in country and province scopes.
			const auto targets = mercator::eu4::script::parse(
				"a = { has_saved_global_event_target = wrong_religion_province } b = { has_saved_global_event_target = missing_target }");
			const auto first = targets.nodes[0].first_child, second = targets.nodes[first].next_sibling;
			expect(preview_eval_trigger(targets, first, {&catalog, 1, 1444}) == true && preview_eval_trigger(targets, second, {&catalog, 1, 1444}) == false &&
				preview_eval_trigger(targets, first, {&catalog, 1, 1444, 2}) == true,
				"has_saved_global_event_target did not read the saved targets");
		}
		// The Celestial Empire: is_emperor_of_china reads catalog.celestial_emperor, and the Mandate scales positive_mandate /
		// negative_mandate on the emperor only, with Mandate of Heaven (negative at 25: half strength, -0.25 manpower).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(unsigned id = 1; id < 3; ++id) catalog.countries[id].owned = true;
			catalog.celestial_emperor = 2;
			const auto doc = mercator::eu4::script::parse("a = { is_emperor_of_china = yes }");
			const auto first = doc.nodes[0].first_child;
			expect(preview_eval_trigger(doc, first, {&catalog, 2, 1444}) == true && preview_eval_trigger(doc, first, {&catalog, 1, 1444}) == false,
				"is_emperor_of_china did not read the catalog's Emperor of China");
			catalog.level_static_modifiers["negative_mandate"] = {{"global_manpower_modifier", -0.5}};
			catalog.level_static_modifiers["positive_mandate"] = {{"global_unrest", -2.5}};
			catalog.celestial_mandate = 25;
			preview_apply_level_modifiers(catalog);
			expect(catalog.countries[2].start_modifiers["global_manpower_modifier"] == 0.0, "the Mandate applied without Mandate of Heaven");
			catalog.active_dlcs.push_back("Mandate of Heaven");
			preview_apply_level_modifiers(catalog);
			expect(std::abs(catalog.countries[2].start_modifiers["global_manpower_modifier"] + 0.25) < 1e-9 &&
				catalog.countries[1].start_modifiers["global_manpower_modifier"] == 0.0 && catalog.countries[2].start_modifiers["global_unrest"] == 0.0,
				"negative_mandate at Mandate 25 was not half strength on the emperor alone");
			catalog.celestial_mandate = 80;
			preview_apply_level_modifiers(catalog);
			expect(catalog.countries[2].start_modifiers["global_manpower_modifier"] == 0.0 && std::abs(catalog.countries[2].start_modifiers["global_unrest"] + 1.5) < 1e-9,
				"positive_mandate at Mandate 80 was not 0.6 strength");
			// The monthly Mandate change: stability 2 (+0.8) and 400 tributary development (+0.6) a year, a twelfth a month.
			catalog.countries[2].stability = 2;
			catalog.countries[1].overlord = 2; catalog.countries[1].subject_type = "tributary_state"; catalog.countries[1].total_development = 400;
			preview_celestial_month(catalog);
			expect(std::abs(catalog.celestial_mandate - (80.0 + 1.4 / 12.0)) < 1e-9, "the Mandate did not change by a twelfth of stability and tributary terms");
			// A monument's tier gives its country_modifiers to the owner while can_use_modifiers_trigger holds (the Forbidden
			// City: imperial_mandate +0.03, whole each month), its province_modifiers to the province, and both go when it fails.
			catalog.province_profiles.resize(2);
			catalog.owners.assign(2, 2);
			catalog.province_profiles[1].great_projects.emplace_back("forbidden_city", 1);
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"t = { owner = { has_country_flag = celestial } }")));
			preview_catalog::great_project_def def;
			def.document = uint32_t(catalog.event_documents.size() - 1);
			def.can_use = catalog.event_documents.back()->nodes[0].first_child;
			def.country_modifiers[1] = {{"imperial_mandate", 0.03}};
			def.province_modifiers[1] = {{"local_tax_modifier", 0.5}};
			catalog.great_project_defs["forbidden_city"] = def;
			catalog.province_local_tax.assign(2, 0.0);
			preview_great_project_modifiers(catalog, 1444);
			expect(preview_country_modifier(catalog.countries[2], "imperial_mandate") == 0.0 && catalog.province_local_tax[1] == 0.0,
				"a monument's modifiers applied while can_use_modifiers_trigger failed");
			catalog.countries[2].flags.push_back("celestial");
			preview_great_project_modifiers(catalog, 1444);
			const double before = catalog.celestial_mandate;
			preview_celestial_month(catalog);
			expect(std::abs(preview_country_modifier(catalog.countries[2], "imperial_mandate") - 0.03) < 1e-12 && catalog.province_local_tax[1] == 0.5 &&
				std::abs(catalog.celestial_mandate - (before + 1.4 / 12.0 + 0.03)) < 1e-9,
				"the monument's tier modifiers were not applied, or imperial_mandate was not counted whole in the month");
			catalog.countries[2].flags.clear();
			preview_great_project_modifiers(catalog, 1444);
			expect(std::abs(preview_country_modifier(catalog.countries[2], "imperial_mandate")) < 1e-12 && std::abs(catalog.province_local_tax[1]) < 1e-12,
				"the monument's modifiers were not taken away when can_use_modifiers_trigger failed");
			// The player's state sounds: nothing on the first call, then a declaration by and on the player, peace, stability.
			{
				preview_state_sound_memory memory;
				catalog.countries[2].stability = 0;
				catalog.wars.clear();
				expect(preview_state_sound(catalog, 2, memory).empty(), "a state sound played on the first look at the player");
				catalog.wars.push_back({{2, 3}, {4}, L"A"});
				expect(preview_state_sound(catalog, 2, memory) == "declarewar", "no declarewar when the player declared");
				catalog.wars.push_back({{4}, {2}, L"B"});
				expect(preview_state_sound(catalog, 2, memory) == "declarewar_onus", "no declarewar_onus when war was declared on the player");
				catalog.wars.push_back({{4}, {5, 2}, L"C"});
				expect(preview_state_sound(catalog, 2, memory).empty(), "a declaration sound played for a war the player was called into");
				catalog.wars.erase(catalog.wars.begin());
				expect(preview_state_sound(catalog, 2, memory) == "peace_accepted", "no peace_accepted when the player left a war");
				catalog.countries[2].stability = 1;
				expect(preview_state_sound(catalog, 2, memory) == "stabilityup", "no stabilityup when the player's stability rose");
				catalog.countries[2].stability = -1;
				expect(preview_state_sound(catalog, 2, memory) == "stabilitydown", "no stabilitydown when the player's stability fell");
				expect(preview_state_sound(catalog, 2, memory).empty(), "a state sound played with nothing changed");
				catalog.uprisings.assign(catalog.countries.size(), 0);
				catalog.uprisings[3] = 1;
				expect(preview_state_sound(catalog, 2, memory).empty(), "revolt played for another country's uprising");
				catalog.uprisings[2] = 1;
				expect(preview_state_sound(catalog, 2, memory) == "revolt", "no revolt when the player's rebels rose");
				catalog.uprisings.clear();
				catalog.wars.clear();
			}
		}
		// Colonial nations (preview_colonial_nations_month): more than MAX_CROWN_COLONIES (4) cored overseas cities in one
		// colonial region make one in the first dormant slot, a subject of the colonizer; later cities there join it.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].owned = true;
			catalog.countries[1].tag = "TST";
			catalog.countries[1].capital = 1;
			catalog.countries[2].tag = "C00";
			catalog.colonial_nation_slots = {2};
			const size_t n = 8;
			catalog.owners.assign(n, 0);
			catalog.controllers.assign(n, 0);
			catalog.province_profiles.resize(n);
			catalog.in_colonial_region.assign(n, false);
			catalog.colonial_region_key.assign(n, "");
			catalog.owners[1] = catalog.controllers[1] = 1;
			catalog.province_profiles[1].continent = 1;
			for(size_t p = 2; p < n; ++p) {
				catalog.province_profiles[p].continent = 2;
				catalog.in_colonial_region[p] = true;
				catalog.colonial_region_key[p] = "colonial_test";
			}
			const auto settle = [&](size_t p) { catalog.owners[p] = catalog.controllers[p] = 1; catalog.province_profiles[p].core_countries = {1}; };
			for(size_t p = 2; p <= 5; ++p) settle(p);
			expect(preview_colonial_nations_month(catalog).empty() && !catalog.countries[2].owned, "four overseas cities made a colonial nation");
			settle(6);
			const auto moved = preview_colonial_nations_month(catalog);
			expect(moved.size() == 5 && catalog.countries[2].overlord == 1 &&
				std::ranges::all_of(moved, [&](uint16_t p) { return catalog.owners[p] == 2; }) &&
				catalog.countries[2].colonial_nation_region == "colonial_test" && catalog.owners[1] == 1,
				"the fifth overseas city did not make a colonial nation of all five");
			catalog.countries[2].owned = 5; // the province count, which the economy pass recounts after ownership changes
			settle(7);
			expect(preview_colonial_nations_month(catalog).size() == 1 && catalog.owners[7] == 2, "a later city in the region did not join the colonial nation");

		}
		// A new colonial nation is named by its region's first names entry whose trigger holds for the overlord, with
		// [Root.GetAdjective] filled; a human overlord gets NewColonialCountryPopup; the popup's subject type checkboxes
		// swap the subject and overlord modifiers (preview_change_colonial_type).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].owned = true;
			catalog.countries[1].tag = "TST";
			catalog.countries[1].name = L"Testland";
			catalog.countries[1].adjective = L"Testish";
			catalog.countries[1].capital = 1;
			catalog.countries[2].tag = "C00";
			catalog.colonial_nation_slots = {2};
			catalog.player = 1;
			const size_t n = 7;
			catalog.owners.assign(n, 0);
			catalog.controllers.assign(n, 0);
			catalog.province_profiles.resize(n);
			catalog.in_colonial_region.assign(n, false);
			catalog.colonial_region_key.assign(n, "");
			catalog.owners[1] = catalog.controllers[1] = 1;
			catalog.province_profiles[1].continent = 1;
			for(size_t p = 2; p < n; ++p) {
				catalog.province_profiles[p].continent = 2;
				catalog.in_colonial_region[p] = true;
				catalog.colonial_region_key[p] = "colonial_test";
				catalog.owners[p] = catalog.controllers[p] = 1;
				catalog.province_profiles[p].core_countries = {1};
			}
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"names = { trigger = { tag = OTH } name = COLONIAL_TEST_Other } names = { name = COLONIAL_TEST_Ours }")));
			auto const& names = *catalog.event_documents[0];
			const auto first = names.nodes[0].first_child, second = names.nodes[first].next_sibling;
			catalog.colonial_region_names["colonial_test"] = {{0, names.nodes[first].first_child, "COLONIAL_TEST_Other"}, {0, 0, "COLONIAL_TEST_Ours"}};
			catalog.event_texts["COLONIAL_TEST_Other"] = L"Wrong";
			catalog.event_texts["COLONIAL_TEST_Ours"] = L"[Root.GetAdjective] Test";
			(void)second;
			catalog.colonial_subject_types = {"crown_colony", "private_enterprise"};
			catalog.subject_types["crown_colony"].modifiers = {{"global_tariffs", 0.1}};
			catalog.subject_types["private_enterprise"].modifiers = {{"global_trade_power", 0.2}};
			catalog.subject_overlord_modifiers["crown_colony"] = {"crown_colony_overlord"};
			catalog.subject_overlord_modifiers["private_enterprise"] = {"private_enterprise_overlord"};
			catalog.named_modifiers["crown_colony_overlord"] = {{"land_forcelimit", 1.0}};
			catalog.named_modifiers["private_enterprise_overlord"] = {{"naval_forcelimit", 2.0}};
			preview_colonial_nations_month(catalog);
			auto const& made = catalog.countries[2];
			expect(made.name == L"Testish Test" && made.subject_type == "crown_colony", "the colonial nation was not named from its region's names");
			expect(catalog.new_colonial_popups == std::vector<unsigned>{2}, "the player's new colonial nation did not queue its popup");
			expect(preview_country_modifier(catalog.countries[1], "land_forcelimit") == 1.0, "the crown colony's overlord modifier was not applied");
			expect(preview_change_colonial_type(catalog, 2, "private_enterprise") &&
				preview_country_modifier(catalog.countries[1], "land_forcelimit") == 0.0 && preview_country_modifier(catalog.countries[1], "naval_forcelimit") == 2.0 &&
				preview_country_modifier(made, "global_tariffs") == 0.0 && preview_country_modifier(made, "global_trade_power") == 0.2,
				"changing the colonial type did not swap the subject and overlord modifiers");
		}
		// Great projects from a mod's definition (no vanilla key or number): the upgrade price and months scale with the
		// owner's and the province's modifiers (FUN_1407d7430, FUN_1407d6a50); the finished upgrade raises the tier and
		// runs on_upgraded; the area and region modifiers reach only the owner's provinces there (FUN_14095dff0);
		// conditional modifiers follow their trigger; add_great_project_tier adds tiers.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			catalog.countries[1].owned = catalog.countries[2].owned = true;
			catalog.countries[1].tag = "TST";
			catalog.countries[2].tag = "OTH";
			const size_t n = 6;
			catalog.owners.assign(n, 1);
			catalog.controllers.assign(n, 1);
			catalog.owners[3] = catalog.controllers[3] = 2;
			catalog.province_profiles.resize(n);
			const uint32_t areas[n] = {0, 1, 1, 1, 2, 3}, regions[n] = {0, 1, 1, 1, 1, 2};
			for(size_t p = 1; p < n; ++p) { catalog.province_profiles[p].area = areas[p]; catalog.province_profiles[p].region = regions[p]; }
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"modded_spire = { start = 1 date = 1.01.01 time = { months = 40 } build_cost = 700 starting_tier = 0 type = monument "
				"can_use_modifiers_trigger = { always = yes } can_upgrade_trigger = { always = yes } "
				"tier_0 = { upgrade_time = { months = 0 } cost_to_upgrade = { factor = 0 } } "
				"tier_1 = { upgrade_time = { months = 6 } cost_to_upgrade = { factor = 300 } "
				"province_modifiers = { local_great_project_upgrade_time = 0.25 } area_modifier = { local_build_cost = -0.1 } "
				"region_modifier = { local_build_time = -0.2 } country_modifiers = { global_tax_modifier = 0.1 } "
				"conditional_modifier = { trigger = { always = yes } modifier = { prestige = 1 } } "
				"conditional_modifier = { trigger = { always = no } modifier = { legitimacy = 1 } } "
				"on_upgraded = { set_province_flag = spire_raised } } "
				"tier_2 = { upgrade_time = { months = 12 } cost_to_upgrade = { factor = 600 } } "
				"tier_3 = { upgrade_time = { months = 24 } cost_to_upgrade = { factor = 1200 } } }")));
			auto const& doc = *catalog.event_documents[0];
			preview_catalog::great_project_def def;
			preview_read_great_project(doc, doc.nodes[0].first_child, def);
			expect(def.type == "monument" && def.build_cost == 700 && def.build_days == 1200 && def.upgrade_cost[2] == 600 &&
				def.upgrade_days[3] == 720 && def.area_modifiers[1].size() == 1 && def.region_modifiers[1].size() == 1 &&
				def.conditional_modifiers[1].size() == 2 && def.on_upgraded[1] && def.can_upgrade, "a modded great project was not read whole");
			catalog.great_project_defs["modded_spire"] = def;
			catalog.province_profiles[1].great_projects = {{"modded_spire", 0}};
			auto& owner = catalog.countries[1];
			owner.military.treasury = 1000;
			owner.start_modifiers["great_project_upgrade_cost"] = -0.25;
			catalog.province_profiles[1].local_great_project_upgrade_cost = -0.25;
			owner.start_modifiers["great_project_upgrade_time"] = 0.5;
			expect(preview_great_project_upgrade_cost(catalog, 1, 1, "modded_spire", 1) == 150.0 &&
				preview_great_project_upgrade_days(catalog, 1, 1, "modded_spire", 1) == 270, "the upgrade price or days ignore the modifiers (6 months = 180 days)");
			expect(!preview_can_upgrade_great_project(catalog, 2, 1, "modded_spire"), "another country may upgrade the project");
			expect(preview_start_great_project_upgrade(catalog, 1, 1, "modded_spire") && owner.military.treasury == 850.0 &&
				!preview_can_upgrade_great_project(catalog, 1, 1, "modded_spire"), "starting the upgrade did not pay once");
			expect(owner.military.expense_book[35] == 150.0, "the upgrade was not booked as great project spending");
			// Boosts (defines through the overlay in a mod; here the fallbacks): 250 ducats or 10,000 men for 730 days, at most
			// 5 with shift, refused without the means. 270 days minus one boost leaves the end before today: finished.
			owner.military.manpower = 5000;
			expect(preview_great_project_boost_refusal(catalog, 1, 1, "modded_spire", true) == "CANNOT_SPEND_MANPOWER_TO_BOOST_PROGRESS_NOT_ENOUGH_MANPOWER" &&
				preview_great_project_boost_refusal(catalog, 2, 1, "modded_spire", false) == "CANNOT_BOOST_PROGRESS_NO_CONSTRUCTION",
				"a boost was allowed without manpower or without a construction");
			catalog.today = 10;
			for(int d = 0; d < 259; ++d) preview_advance_great_projects(catalog);
			expect(preview_great_project_tier(catalog, 1, "modded_spire") == 0, "the upgrade finished early");
			catalog.today = 269;
			preview_advance_great_projects(catalog);
			expect(preview_great_project_tier(catalog, 1, "modded_spire") == 0, "the upgrade finished a day early");
			catalog.today = 270;
			preview_advance_great_projects(catalog);
			expect(preview_great_project_tier(catalog, 1, "modded_spire") == 1 && catalog.province_profiles[1].flags.contains("spire_raised"),
				"the upgrade did not raise the tier and run on_upgraded");
			preview_great_project_modifiers(catalog, 1450);
			auto const& pp = catalog.province_profiles;
			expect(pp[1].local_great_project_upgrade_time == 0.25 && pp[2].local_great_project_upgrade_time == 0.0, "the province modifier spread");
			expect(pp[1].local_build_cost == -0.1 && pp[2].local_build_cost == -0.1 && pp[3].local_build_cost == 0.0 && pp[4].local_build_cost == 0.0,
				"the area modifier did not reach exactly the owner's provinces of the area");
			expect(pp[1].local_build_time == -0.2 && pp[4].local_build_time == -0.2 && pp[3].local_build_time == 0.0 && pp[5].local_build_time == 0.0,
				"the region modifier did not reach exactly the owner's provinces of the region");
			expect(preview_country_modifier(owner, "global_tax_modifier") == 0.1 && preview_country_modifier(owner, "prestige") == 1.0 &&
				preview_country_modifier(owner, "legitimacy") == 0.0, "the country or conditional modifiers are wrong");
			catalog.owners[2] = catalog.controllers[2] = 2;
			preview_great_project_modifiers(catalog, 1450);
			expect(pp[2].local_build_cost == 0.0 && pp[2].local_build_time == 0.0 && pp[1].local_build_cost == -0.1, "a lost province kept the area modifier");
			auto effect = mercator::eu4::script::parse("add_great_project_tier = { type = modded_spire tier = 1 }");
			preview_effect_context ctx;
			ctx.catalog = &catalog;
			ctx.country = 1;
			ctx.province = 1;
			preview_run_effects(effect, 0, ctx);
			expect(preview_great_project_tier(catalog, 1, "modded_spire") == 2, "add_great_project_tier did not add a tier");
			preview_great_project_modifiers(catalog, 1450);
			expect(pp[1].local_build_cost == 0.0 && preview_country_modifier(owner, "prestige") == 0.0, "the tier 1 modifiers stayed at tier 2");
			// Tier 3: 24 months = 720 days, x 1.5 = 1080. Shift-boosting stops after two: the end has passed.
			owner.military.treasury = 600 + 2 * 250 + 100; // the price 1200 x 0.5
			expect(preview_start_great_project_upgrade(catalog, 1, 1, "modded_spire"), "the tier 3 upgrade did not start");
			// Cancelling (FUN_141398460): all 600 back at no progress; half once past REGAIN_COST_BEFORE_PROGRESS (0.1 of 1080
			// days); only the builder may cancel.
			expect(!preview_cancel_great_project_upgrade(catalog, 2, 1, "modded_spire"), "another country cancelled the upgrade");
			expect(preview_cancel_great_project_upgrade(catalog, 1, 1, "modded_spire") && owner.military.treasury == 1200.0 &&
				!preview_great_project_upgrading(catalog, 1, "modded_spire"), "an early cancel did not return the whole price");
			expect(preview_start_great_project_upgrade(catalog, 1, 1, "modded_spire"), "the tier 3 upgrade did not restart");
			catalog.today += 200;
			expect(preview_cancel_great_project_upgrade(catalog, 1, 1, "modded_spire") && owner.military.treasury == 900.0,
				"a late cancel did not return half the price");
			catalog.today -= 200;
			owner.military.treasury = 1200.0;
			expect(preview_start_great_project_upgrade(catalog, 1, 1, "modded_spire"), "the tier 3 upgrade did not start again");
			const auto* up = preview_great_project_upgrading(catalog, 1, "modded_spire");
			expect(up && up->end == int(catalog.today) + 1080, "the tier 3 upgrade does not end 1080 days on");
			expect(preview_boost_great_project(catalog, 1, 1, "modded_spire", false, 5) == 2 && owner.military.treasury == 100.0 &&
				up->end <= int(catalog.today), "shift-boosting did not spend twice and bring the end 1460 days forward");
			expect(preview_great_project_boost_refusal(catalog, 1, 1, "modded_spire", false) == "CANNOT_SPEND_MONEY_TO_BOOST_PROGRESS_NOT_ENOUGH_CASH",
				"a boost was allowed without cash");
			preview_advance_great_projects(catalog);
			expect(preview_great_project_tier(catalog, 1, "modded_spire") == 3, "the boosted upgrade did not finish");
		}
		// Forming a nation (change_tag): the country takes the dormant tag's name, flag and national ideas (the old traditions
		// and unlocked ideas come off its modifiers, the new ones go on, as many ideas unlocked), the dormant slot keeps the
		// old identity, and change_tag to an existing tag is refused. set_government_rank, set_capital = PREV from a province's
		// ROOT scope, swap_non_generic_missions, change_primary_culture and override/restore_country_name follow it.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			auto& c = catalog.countries[1];
			c.owned = 2; c.tag = "CAS"; c.name = c.label = L"Castile"; c.adjective = L"Castilian"; c.flag = "gfx/flags/CAS.tga";
			c.national_traditions = {{"infantry_power", 0.1}};
			c.national_idea_modifiers = {{{"global_tax_modifier", 0.1}}, {{"discipline", 0.05}}};
			c.national_ideas_unlocked = 1;
			c.national_ideas_key = "CAS_ideas";
			c.start_modifiers = {{"infantry_power", 0.1}, {"global_tax_modifier", 0.1}};
			c.missions.push_back({}); c.missions.back().key = "cas_mission";
			c.capital = 1; c.culture_key = "castillian";
			c.start_tag = c.mission_start_tag = "CAS";
			auto& d = catalog.countries[2];
			d.tag = "SPA"; d.name = d.label = L"Spain"; d.adjective = L"Spanish"; d.flag = "gfx/flags/SPA.tga";
			d.national_traditions = {{"morale", 0.15}};
			d.national_idea_modifiers = {{{"colonists", 1.0}}, {{"global_trade_power", 0.1}}};
			d.national_ideas_key = "SPA_ideas";
			d.missions.push_back({}); d.missions.back().key = "spa_mission";
			d.start_tag = d.mission_start_tag = "SPA";
			catalog.tag_index = {{"CAS", 1u}, {"SPA", 2u}};
			catalog.owners = {0, 1, 1};
			catalog.province_profiles.resize(3);
			catalog.province_profiles[1].original_id = 214; catalog.province_profiles[2].original_id = 217;
			catalog.culture_groups["castillian"] = "iberian"; catalog.culture_groups["andalucian"] = "iberian";
			catalog.event_texts["SPA_ALT"] = L"Hispania";
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"move_capital_effect = { ROOT = { set_capital = PREV } }")));
			catalog.scripted_effects["move_capital_effect"] = {0u, catalog.event_documents[0]->nodes[0].first_child};
			const auto run = [&](std::string const& script, unsigned country = 1) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = country;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			expect(run("change_tag = SPA swap_non_generic_missions = yes set_government_rank = 3 217 = { move_capital_effect = yes }"
				" change_primary_culture = andalucian") == 0, "forming Spain left effects unhandled");
			expect(c.tag == "SPA" && c.name == L"Spain" && c.adjective == L"Spanish" && c.flag == "gfx/flags/SPA.tga" &&
				catalog.tag_index.at("SPA") == 1 && catalog.tag_index.at("CAS") == 2 && d.tag == "CAS" && d.name == L"Castile",
				"change_tag did not give the country the new tag's identity and park the old one in the dormant slot");
			expect(preview_country_modifier(c, "infantry_power") == 0.0 && preview_country_modifier(c, "global_tax_modifier") == 0.0 &&
				preview_country_modifier(c, "morale") == 0.15 && preview_country_modifier(c, "colonists") == 1.0 &&
				preview_country_modifier(c, "global_trade_power") == 0.0 && c.national_ideas_unlocked == 1 &&
				c.national_ideas_key == "SPA_ideas" && d.national_ideas_key == "CAS_ideas",
				"change_tag did not swap the national traditions, unlocked ideas and idea group key");
			expect(c.missions.size() == 1 && c.missions[0].key == "spa_mission" && c.rank == 3 && c.capital == 2 &&
				c.culture_key == "andalucian" && c.culture_group_key == "iberian",
				"the formation's missions, rank, capital or culture were not applied");
			expect(c.start_tag == "CAS" && d.start_tag == "SPA" && c.mission_start_tag == "SPA" && d.mission_start_tag == "CAS",
				"start_tag changed, or mission_start_tag did not follow the swapped mission trees");
			catalog.province_labels = {L"", L"Toledo"};
			catalog.province_profiles[2].capital_name = catalog.province_profiles[2].start_capital_name = 1;
			expect(run("217 = { rename_capital = Sevilla }") == 0 && catalog.province_profiles[2].start_capital_name == 1 &&
				catalog.province_labels.at(catalog.province_profiles[2].capital_name) == L"Sevilla",
				"rename_capital did not rename the capital, or changed the history name");
			expect(run("override_country_name = SPA_ALT") == 0 && c.name == L"Hispania" && run("restore_country_name = yes") == 0 &&
				c.name == L"Spain", "override_country_name or restore_country_name did not change the name");
			expect(run("change_tag = CAS", 1) == 0 && c.tag == "CAS" && run("change_tag = SPA", 2) == 1,
				"change_tag to an existing tag was not refused");
		}
		// Ruler and heir religion and culture: kept where they differ from the state religion / primary culture. set_ruler_religion
		// (a key or a scope such as overlord), set_heir_religion, set_heir_culture and define_heir's culture/religion set them; the
		// triggers read them; the heir's pass to the ruler at the coronation; change_religion converts ruler and heir.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			auto& c = catalog.countries[1];
			c.owned = 1; c.tag = "LFN"; c.religion_key = "confucianism"; c.culture_key = "hakka"; c.heir = L"Heir"; c.ruler = L"Ruler";
			c.overlord = 2;
			auto& o = catalog.countries[2];
			o.owned = 1; o.tag = "OVL"; o.religion_key = "sunni"; o.culture_key = "manchu";
			catalog.tag_index = {{"LFN", 1u}, {"OVL", 2u}};
			for(auto const* r : {"confucianism", "sunni", "catholic"}) catalog.religion_country_modifiers[r] = {};
			catalog.culture_groups = {{"hakka", "chinese"}, {"manchu", "tungusic"}, {"manchu_new", "tungusic"}};
			const auto run = [&](std::string const& script) {
				const auto doc = mercator::eu4::script::parse("e = { " + script + " }");
				preview_effect_context ctx;
				ctx.catalog = &catalog; ctx.country = 1;
				preview_run_effects(doc, doc.nodes[0].first_child, ctx);
				return ctx.unhandled;
			};
			const auto holds = [&](std::string const& script) {
				const auto doc = mercator::eu4::script::parse("t = { " + script + " }");
				return preview_eval_trigger(doc, doc.nodes[0].first_child, preview_trigger_scope{&catalog, 1, 1444});
			};
			expect(run("set_ruler_religion = catholic set_heir_religion = overlord set_heir_culture = manchu_new") == 0,
				"setting the ruler's and heir's religion or culture was unhandled");
			expect(holds("ruler_religion = catholic") == true && holds("religion = confucianism") == true && holds("NOT = { ruler_religion = ROOT }") == true &&
				holds("heir_religion = sunni") == true && holds("heir_culture = manchu_new") == true && holds("ruler_culture = hakka") == true,
				"the ruler's and heir's religion and culture triggers did not read the set values");
			preview_crown_heir(catalog, 1);
			expect(preview_ruler_religion(c) == "sunni" && preview_ruler_culture(c) == "manchu_new" && c.heir_religion_key.empty(),
				"the heir's religion and culture did not pass to the ruler at the coronation");
			expect(run("define_heir = { name = Next culture = OVL religion = catholic }") == 0 && preview_heir_culture(c) == "manchu" &&
				preview_heir_religion(c) == "catholic", "define_heir's culture and religion were not kept");
			expect(run("change_religion = catholic") == 0 && preview_ruler_religion(c) == "catholic" && preview_heir_religion(c) == "catholic" &&
				c.ruler_religion_key.empty(), "change_religion did not convert the ruler and heir");
		}
		// The player sends a colonist (preview_send_colonist): an unowned, known land province within the colonial range of
		// the country's ports, with a free colonist; the travel takes 0.3 x (distance + 1) + 1 days.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			auto& k = catalog.countries[1];
			k.owned = true;
			k.tag = "TST";
			k.start_modifiers["colonists"] = 1;
			k.start_modifiers["range"] = 100;
			catalog.technologies[1].resize(1);
			catalog.technologies[1][0].modifiers.push_back({"range", 100.0});
			catalog.owners = {0, 1, 0, 0};
			catalog.controllers = {0, 1, 0, 0};
			catalog.water_province.assign(4, false);
			catalog.impassable.assign(4, false);
			catalog.province_profiles.resize(4);
			catalog.province_profiles[1].coastal = true;
			catalog.province_profiles[1].core_countries = {1};
			for(auto& profile : catalog.province_profiles) profile.discovered_by = {"TST"};
			catalog.army_positions = {glm::vec2{0.f}, glm::vec2{0.f, 0.f}, glm::vec2{.5f, 0.f}, glm::vec2{1.f, 1.f}};
			const glm::vec2 map{100.f, 100.f};
			expect(preview_send_colonist_refusal(catalog, 1, 3, map) == "COLONIAL_RANGE", "a province 141 away was in a range of 100");
			expect(preview_send_colonist_refusal(catalog, 1, 1, map) == "[not colonisable]", "an owned province could be colonised");
			expect(preview_send_colonist(catalog, 1, 2, map) && catalog.colonies.size() == 1 && catalog.colonies[0].travel_days == int(0.3 * 51.0) + 1,
				"the colonist was not sent to a province 50 away, or its travel time is wrong");
			expect(preview_send_colonist_refusal(catalog, 1, 2, map) == "NOSF_ALREADY_COLONISED", "a second colonist could go to a colony under way");
			catalog.owners.push_back(0); catalog.controllers.push_back(0); catalog.water_province.push_back(false); catalog.impassable.push_back(false);
			catalog.province_profiles.emplace_back().discovered_by = {"TST"};
			catalog.army_positions.push_back({.3f, 0.f});
			expect(preview_send_colonist_refusal(catalog, 1, 4, map) == "NOCOLONISTS", "a second colonist went out with one colonist");
			// The colonist arrives on its day (preview_colonists_day): settlers only once the travel days have run out.
			{
				const int days = catalog.colonies[0].travel_days;
				for(int d = 1; d < days; ++d) preview_colonists_day(catalog);
				expect(catalog.colonies[0].travel_days == 1 && catalog.colonies[0].settlers == 0, "the colonist arrived before its travel time");
				preview_colonists_day(catalog);
				expect(catalog.colonies[0].travel_days == 0 && catalog.colonies[0].settlers == 10000, "the colonist did not settle on its arrival day");
			}
			// A month's growth is a twelfth of the yearly colonial growth (FUN_1409f8720; Harbor #345: 54.583 -> 57.916 at 40).
			catalog.colonies = {{2, 1, 0, 54583}};
			k.start_modifiers["global_colonial_growth"] = 40;
			k.start_modifiers["colonist_placement_chance"] = 0;
			std::mt19937 dice{1};
			preview_ai_colonies_month(catalog, 1, map, dice);
			expect(catalog.colonies.size() == 1 && catalog.colonies[0].settlers == 57916,
				"a month of 40 yearly colonial growth did not add 3.333 settlers");
		}
		// Missions: one completes when its required missions are completed and its trigger holds, once; the effect runs.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.countries[1].military.treasury = 10;
			catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
				"a = { trigger = { always = yes } effect = { add_treasury = 25 } } b = { trigger = { always = yes } effect = { add_treasury = 100 } } "
				"c = { trigger = { always = no } }")));
			auto const& doc = *catalog.event_documents[0];
			const auto block = [&](uint32_t top, std::string_view key) {
				for(auto child = doc.nodes[top].first_child; child; child = doc.nodes[child].next_sibling) if(doc.nodes[child].key == key) return child;
				return uint32_t(0);
			};
			uint32_t top = doc.nodes[0].first_child;
			for(const auto* key : {"a", "b", "c"}) {
				preview_mission_cell m;
				m.key = key;
				m.name = simple_fs::utf8_to_native(key);
				m.slot = 1;
				m.row = unsigned(catalog.countries[1].missions.size() + 1);
				m.trigger = block(top, "trigger");
				m.effect = block(top, "effect");
				if(m.key == "b") { m.required_keys = {"a"}; m.required = L"a"; }
				catalog.countries[1].missions.push_back(m);
				top = doc.nodes[top].next_sibling;
			}
			auto const& c = catalog.countries[1];
			expect(preview_mission_ready(catalog, 1, 0, 1444) && !preview_mission_ready(catalog, 1, 1, 1444) && !preview_mission_ready(catalog, 1, 2, 1444),
				"only the mission without prerequisites and with a holding trigger can be completed");
			expect(preview_mission_tooltip(catalog, 1, 1, 1444).find(L"Not yet available") != std::wstring::npos, "a locked mission's tooltip does not say so");
			expect(preview_mission_tooltip(catalog, 1, 2, 1444).find(L"(no) always = no") != std::wstring::npos, "a mission's tooltip does not list its failing condition");
			preview_complete_mission(catalog, 1, 0, 0, 1444);
			expect(c.missions[0].completed && std::abs(c.military.treasury - 35) < 1e-9, "completing a mission did not run its effect");
			expect(!preview_mission_ready(catalog, 1, 0, 1444) && preview_mission_ready(catalog, 1, 1, 1444), "a completed mission did not unlock the next or could be completed again");
			preview_ai_missions(catalog, 1, 0, 1444);
			expect(c.missions[1].completed && !c.missions[2].completed && std::abs(c.military.treasury - 135) < 1e-9, "the AI pass did not complete the ready mission only");
		}
		// The player's decisions: taken when potential and allow hold (ai_will_do does not apply), refused otherwise.
		{
			const auto setup = [](preview_catalog& catalog, std::string const& potential, std::string const& allow) {
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				catalog.countries[1].military.treasury = 10;
				catalog.event_documents.push_back(std::make_shared<mercator::eu4::script::Document>(mercator::eu4::script::parse(
					"d = { potential = { " + potential + " } allow = { " + allow + " } effect = { add_treasury = 25 } ai_will_do = { factor = 0 } }")));
				auto const& doc = *catalog.event_documents[0];
				preview_catalog::decision_entry d;
				d.key = "d";
				for(auto child = doc.nodes[doc.nodes[0].first_child].first_child; child; child = doc.nodes[child].next_sibling) {
					auto const& n = doc.nodes[child];
					if(n.key == "potential") d.potential = child;
					else if(n.key == "allow") d.allow = child;
					else if(n.key == "effect") d.effect = child;
					else if(n.key == "ai_will_do") d.ai_will_do = child;
				}
				catalog.decisions = {d};
			};
			{ preview_catalog catalog; setup(catalog, "always = yes", "always = yes");
				expect(preview_ai_pick_decision(catalog, 1, 1444) < 0, "ai_will_do factor 0 must keep the AI from the decision");
				expect(preview_player_take_decision(catalog, 1, 0, 0, 1444) && std::abs(catalog.countries[1].military.treasury - 35) < 1e-9 &&
					catalog.decisions_taken.size() == 1, "the player's decision did not run its effect"); }
			{ preview_catalog catalog; setup(catalog, "always = yes", "always = yes always = no");
				const auto tip = preview_decision_tooltip(catalog, 0, 1, 1444);
				expect(tip.find(L"(yes) always = yes") != tip.npos && tip.find(L"(no) always = no") != tip.npos && tip.find(L"Effects:") != tip.npos &&
					tip.find(L"Effects:") > tip.find(L"(no) always = no"), "The decision tooltip did not list each requirement's result and then the effects"); }
			{ preview_catalog catalog; setup(catalog, "always = yes", "always = no");
				expect(!preview_player_take_decision(catalog, 1, 0, 0, 1444) && catalog.countries[1].military.treasury == 10, "a decision whose allow fails was taken"); }
			{ preview_catalog catalog; setup(catalog, "always = no", "always = yes");
				expect(!preview_player_take_decision(catalog, 1, 0, 0, 1444) && catalog.decisions_taken.empty(), "a decision whose potential fails was taken"); }
			{ preview_catalog catalog; setup(catalog, "always = yes", "always = yes");
				expect(!preview_player_take_decision(catalog, 1, 5, 0, 1444) && !preview_player_take_decision(catalog, 0, 0, 0, 1444), "an unknown decision or country was accepted"); }
		}
		// The pool fund's request queue (FUN_14011ba80 loan repayments, FUN_14011ee10 payment).
		{
			const auto setup = [](preview_catalog& catalog, double pool, double treasury) {
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				auto& m = catalog.countries[1].military;
				m.funds[0] = pool; m.treasury = treasury;
				m.loans = {{100, 4, 60}, {50, 4, 12}}; // costs 120 and 52
			};
			{
				preview_catalog catalog; setup(catalog, 0, 0);
				auto r = preview_ai_loan_requests(catalog, 1);
				expect(r.size() == 2 && std::abs(r[0].cost - 120) < 1e-9 && std::abs(r[1].cost - 52) < 1e-9, "a repayment costs the amount plus the interest still due");
				expect(std::abs(r[0].desire - 5.0 * 2 / 120) < 1e-12 && std::abs(r[1].desire - 5.0 * 2 / 52) < 1e-12, "desire = REPAY_LOAN_BASE_AI_DESIRE x loans / cost");
			}
			{ // The cheaper loan has the higher desire and is paid first; the dearer one does not fit and ends the pass.
				preview_catalog catalog; setup(catalog, 100, 500);
				auto r = preview_ai_loan_requests(catalog, 1);
				preview_ai_pay_requests(catalog, 1, r);
				auto const& m = catalog.countries[1].military;
				expect(m.loans.size() == 1 && m.loans[0].amount == 100 && std::abs(m.treasury - 450) < 1e-9 && std::abs(m.expense_book[16] - 50) < 1e-9,
					"the pool pays the most desired repayment that fits");
			}
			{ // Both fit: both repaid, indices stay valid while erasing.
				preview_catalog catalog; setup(catalog, 200, 500);
				auto r = preview_ai_loan_requests(catalog, 1);
				preview_ai_pay_requests(catalog, 1, r);
				expect(catalog.countries[1].military.loans.empty() && std::abs(catalog.countries[1].military.treasury - 350) < 1e-9, "every fitting repayment is paid");
			}
			{ // The pool allows it but the treasury cannot pay the amount.
				preview_catalog catalog; setup(catalog, 200, 40);
				auto r = preview_ai_loan_requests(catalog, 1);
				preview_ai_pay_requests(catalog, 1, r);
				expect(catalog.countries[1].military.loans.size() == 2, "no repayment without the treasury to pay it");
			}
			{ // A building of higher desire is paid first and the repayment no longer fits.
				preview_catalog catalog; setup(catalog, 100, 500);
				auto r = preview_ai_loan_requests(catalog, 1);
				r.push_back({1.0, 80, -1});
				expect(preview_ai_pay_requests(catalog, 1, r, 80) && catalog.countries[1].military.loans.size() == 2, "the building comes before the repayments");
			}
			{ // A mod's define: desire 0 for repayments puts a building of any value first.
				preview_catalog catalog; setup(catalog, 100, 500);
				catalog.defines.values["NAI.REPAY_LOAN_BASE_AI_DESIRE"] = 0;
				auto r = preview_ai_loan_requests(catalog, 1);
				r.push_back({0.001, 60, -1});
				expect(preview_ai_pay_requests(catalog, 1, r, 60) && catalog.countries[1].military.loans.size() == 2, "a modded repayment desire of 0 ranks below a building");
			}
			{ preview_catalog catalog; catalog.countries.resize(2); expect(preview_ai_loan_requests(catalog, 1).empty(), "no loans, no requests"); }
		}
		// has_great_project: type and minimum tier in a province scope, `any`, no project, and undecided outside a province.
		{
			preview_catalog catalog;
			catalog.countries.resize(2);
			catalog.owners = {0, 1, 1};
			catalog.province_profiles.resize(3);
			catalog.province_profiles[1].great_projects = {{"hagia_sophia", 2}};
			const auto holds = [&](std::string const& script, uint16_t province) {
				const auto doc = mercator::eu4::script::parse("t = { " + script + " }");
				return preview_eval_trigger(doc, doc.nodes[0].first_child, preview_trigger_scope{&catalog, 1, 1444, province});
			};
			expect(holds("has_great_project = { type = hagia_sophia tier = 2 }", 1) == true, "has_great_project at its tier");
			expect(holds("has_great_project = { type = hagia_sophia tier = 3 }", 1) == false, "has_great_project above its tier");
			expect(holds("has_great_project = { type = hagia_sophia }", 1) == true && holds("has_great_project = { type = any tier = 1 }", 1) == true,
				"has_great_project with no tier and with any");
			expect(holds("has_great_project = { type = any tier = 0 }", 2) == false && holds("has_great_project = { type = suez_canal }", 1) == false,
				"has_great_project with no or another project");
			expect(!holds("has_great_project = { type = hagia_sophia }", 0).has_value(), "has_great_project in a country scope must be undecided");
		}
		// The AI's peace demands follow the PEACE_TERMS defines: AAA occupies BBB's provinces 1 - 4; 1 borders AAA's 5,
		// 2 is claimed, 3 is a core, 4 is none of these. NO_INTEREST_MULT 0 (base game) leaves 1 and 4 out; the mod's 1
		// takes them too.
		const auto demanded = [](preview_defines const& defines) {
			preview_catalog catalog;
			catalog.defines = defines;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
			catalog.owners = {0, 2, 2, 2, 2, 1};
			catalog.controllers = {0, 1, 1, 1, 1, 1};
			catalog.province_profiles.resize(6);
			for(uint16_t p = 1; p < 6; ++p) catalog.province_profiles[p].original_id = p;
			catalog.province_profiles[2].claim_countries = {1};
			catalog.province_profiles[3].core_countries = {1};
			catalog.neighbors = {{}, {5}, {}, {}, {}, {1}};
			preview_catalog::war war;
			war.attackers = {1};
			war.defenders = {2};
			auto provinces = preview_ai_peace_terms(catalog, war, true, 100.0).provinces;
			std::ranges::sort(provinces);
			std::string out;
			for(const auto p : provinces) out += char('0' + p);
			return out;
		};
		expect(demanded(vanilla_defines) == "23", "Base peace demands changed");
		expect(demanded(mod_defines) == "1234", "Modded PEACE_TERMS_PROVINCE_NO_INTEREST_MULT did not change the AI's demands");
		// The winner's demand (FUN_140132c40): war score - its enthusiasm + 1. At the war's start the time term
		// (PEACE_TIME_MONTHS 60 x PEACE_TIME_EARLY_FACTOR 0.75 = 45) makes the winner keen, so it asks for more than its
		// war score; the mod's PEACE_TIME_MONTHS 0 removes that.
		{
			const auto cap = [](preview_defines const& defines, int ws) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				for(unsigned c : {1u, 2u}) { catalog.countries[c].owned = true; catalog.countries[c].economy.max_manpower = 1000; catalog.countries[c].military.manpower = 1000; }
				catalog.owners = {0, 1, 2};
				catalog.controllers = catalog.owners;
				catalog.countries[1].capital = 1; catalog.countries[2].capital = 2;
				catalog.today = preview_day(100);
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				war.start = catalog.today;
				return preview_ai_peace_cap(catalog, war, 1, ws);
			};
			const int base_cap = cap(vanilla_defines, 30), mod_cap = cap(mod_defines, 30);
			expect(base_cap > 30 && base_cap - mod_cap == 45, "The winner's demand does not follow its war enthusiasm (PEACE_TIME_MONTHS)");
			expect(cap(vanilla_defines, 90) == 100, "The winner's demand is not held at 100");
		}
		// Gold in the AI's deal (FUN_14098b670, the gold item FUN_1409b4500 / FUN_1409b41b0): with no province of interest
		// the winner asks for gold, one point of war score a round, up to PEACE_COST_GOLD_MAX (5) loans = 25 points; the
		// mod's PEACE_TERMS_GOLD_BASE_MULT 0 takes gold out of the deal.
		{
			const auto deal = [](preview_defines const& defines, double cap) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
				catalog.owners = {0, 1, 2};
				catalog.controllers = catalog.owners;
				catalog.province_profiles.resize(3);
				catalog.province_profiles[2].development = {10, 10, 10}; // a loan of 6 x 0.085 x 30 = 15.3 ducats
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				return preview_ai_peace_terms(catalog, war, true, cap);
			};
			const auto full = deal(vanilla_defines, 60), partial = deal(vanilla_defines, 7), gold_mod = deal(mod_defines, 60);
			expect(full.provinces.empty() && full.gold == 75 && full.cost == 25 && std::abs(partial.gold - 21) < 1e-9 && partial.cost == 7,
				"The AI's deal does not ask for gold up to PEACE_COST_GOLD_MAX loans");
			expect(gold_mod.gold == 0, "The modded PEACE_TERMS_GOLD_BASE_MULT 0 did not remove gold from the deal");
		}
		// War direction (FUN_140d91a10): the quarter's change in the leaders' war score, a year's, and stalled years; the
		// winning side's enthusiasm falls by direction x PEACE_WAR_DIRECTION_FACTOR x PEACE_WAR_DIRECTION_WINNING_MULT
		// (FUN_140370bb0); the mod's factor 1.0 doubles the base 0.5.
		{
			preview_catalog catalog;
			catalog.defines = mod_defines;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) { catalog.countries[c].owned = true; catalog.countries[c].economy.max_manpower = 1000; catalog.countries[c].military.manpower = 1000; }
			catalog.owners = {0, 1, 2};
			catalog.controllers = catalog.owners;
			catalog.countries[1].capital = 1; catalog.countries[2].capital = 2;
			catalog.wars.resize(1);
			auto& war = catalog.wars[0];
			war.attackers = {1};
			war.defenders = {2};
			catalog.today = preview_day(0);
			preview_war_direction_day(catalog);
			war.battle_score = 10;
			catalog.today = preview_day(100);
			preview_war_direction_day(catalog);
			const bool quarter = war.direction_quarter == 10 && war.score_quarter == 10;
			catalog.today = preview_day(370);
			preview_war_direction_day(catalog);
			const bool year = war.direction_year == 10 && war.stalled_years == 0;
			war.battle_score = 12;
			catalog.today = preview_day(740);
			preview_war_direction_day(catalog);
			const bool stalled = war.direction_year == 2 && war.stalled_years == 1;
			war.battle_score = 20;
			catalog.today = preview_day(741);
			preview_war_direction_day(catalog);
			const bool unstalled = war.stalled_years == 0;
			expect(quarter && year && stalled && unstalled, "The war direction and stalled years do not follow the war score");
			war.start = catalog.today;
			const auto enthusiasm = [&](int direction, unsigned c) { war.direction_quarter = direction; return preview_ai_war_enthusiasm(catalog, war, c); };
			const int modded_winner = enthusiasm(0, 1) - enthusiasm(10, 1), modded_loser = enthusiasm(10, 2) - enthusiasm(0, 2);
			catalog.defines.values["NAI.PEACE_WAR_DIRECTION_FACTOR"] = 0.5;
			const int base_winner = enthusiasm(0, 1) - enthusiasm(10, 1), base_loser = enthusiasm(10, 2) - enthusiasm(0, 2);
			expect(base_winner == 25 && base_loser == 5 && modded_winner == 50 && modded_loser == 10,
				"The war enthusiasm does not follow the war direction and PEACE_WAR_DIRECTION_FACTOR");
		}
		// National focus (NCountry.NAT_FOCUS_INCREASE / _DECREASE / _YEARS / _YEARS_RANK): the focus gains, the others lose,
		// and a change waits out the cooldown; a mod's defines change all four.
		{
			preview_catalog catalog;
			preview_country nation;
			nation.ruler = L"r";
			nation.ruler_skills = {4, 2, 4};
			nation.military.focus = 1;
			nation.rank = 2;
			const bool vanilla = preview_monthly_power(catalog.defines, nation, 0) == 6 && preview_monthly_power(catalog.defines, nation, 1) == 7;
			catalog.today = preview_day(0);
			const bool changed = preview_set_focus(catalog, nation, 0) && nation.military.focus == 0;
			const bool blocked = !preview_set_focus(catalog, nation, 2) && preview_focus_wait_days(catalog, nation) == 20 * 365;
			catalog.today = preview_day(20 * 365);
			const bool free_again = preview_focus_wait_days(catalog, nation) == 0;
			catalog.defines.values["NCountry.NAT_FOCUS_INCREASE"] = 5;
			catalog.defines.values["NCountry.NAT_FOCUS_DECREASE"] = -2;
			catalog.defines.values["NCountry.NAT_FOCUS_YEARS"] = 10;
			catalog.defines.values["NCountry.NAT_FOCUS_YEARS_RANK"] = 1;
			const bool focus_modded = preview_monthly_power(catalog.defines, nation, 0) == 12 && preview_monthly_power(catalog.defines, nation, 1) == 3 &&
				preview_focus_cooldown_days(catalog, nation) == 9 * 365;
			expect(vanilla && changed && blocked && free_again && focus_modded, "The national focus does not follow the NAT_FOCUS defines");
		}
		// Unoccupied provinces of the losing war leader may be demanded (FUN_14097c300); an AI refuses a province whose
		// connected land holds forts none of which the enemy has taken (FUN_14036eb10).
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
			catalog.owners = {0, 2, 2, 2, 1};
			catalog.controllers = catalog.owners;
			catalog.province_profiles.resize(5);
			for(uint16_t p = 1; p < 5; ++p) catalog.province_profiles[p].original_id = p;
			catalog.province_profiles[2].claim_countries = {1};
			catalog.province_profiles[1].fort_level = 2;
			catalog.neighbors = {{}, {2}, {1, 3, 4}, {2}, {2}};
			preview_catalog::war war;
			war.attackers = {1};
			war.defenders = {2};
			const auto terms = preview_ai_peace_terms(catalog, war, true, 100.0);
			expect(terms.provinces.size() == 1 && terms.provinces[0] == 2, "The AI does not demand the enemy leader's unoccupied claimed province");
			expect(preview_unoccupied_forts(catalog, war, 2, 2), "A province behind an untaken fort is not refused");
			catalog.controllers[1] = 1;
			expect(!preview_unoccupied_forts(catalog, war, 2, 2), "A province is refused though its fort is taken");
			catalog.controllers[1] = 2;
			// A player's offer is judged by the AI's own rule (FUN_1401bf150, giving side): min(enthusiasm + the taker's war
			// score, 101) less the cost, refused outright behind untaken forts.
			const std::vector<uint16_t> demand{2};
			const auto forts = preview_ai_deal_acceptance_of(catalog, war, 2, 60.0, 20.0, demand);
			const int e = forts.enthusiasm;
			expect(forts.unoccupied_forts && forts.value == std::min(e + 60, 101) - 20 - 1000, "A demand behind untaken forts is not refused");
			catalog.province_profiles[1].fort_level = 0;
			expect(!preview_unoccupied_forts(catalog, war, 2, 2), "A province without forts around is refused");
			const auto open = preview_ai_deal_acceptance_of(catalog, war, 2, 60.0, 19.5, demand);
			expect(!open.unoccupied_forts && open.cost == 20 && open.value == std::min(e + 60, 101) - 20, "The deal acceptance does not follow FUN_1401bf150");
			const auto white = preview_ai_deal_acceptance_of(catalog, war, 2, -double(e), 0.0, {});
			expect(white.value == 0 && preview_ai_deal_acceptance_of(catalog, war, 2, 1.0 - double(e), 0.0, {}).value == 1,
				"A white peace is not accepted exactly when the enthusiasm exceeds the AI's own lead");
			// A mod's PEACE_WAR_DIRECTION_FACTOR moves the enthusiasm and so the verdict on the same offer.
			war.direction_quarter = 10;
			const int before = preview_ai_deal_acceptance_of(catalog, war, 2, 30.0, 25.0, demand).value;
			catalog.defines.values["NAI.PEACE_WAR_DIRECTION_FACTOR"] = 4.0;
			const int after = preview_ai_deal_acceptance_of(catalog, war, 2, 30.0, 25.0, demand).value;
			expect(after != before, "PEACE_WAR_DIRECTION_FACTOR does not change the acceptance of a player's offer");
		}
		// The AI's units (FUN_1402e4690): the best-scored unit of the country's unit type, +2 for its historical units; the
		// regiments follow with their morale cut to UNIT_TYPE_CHANGE_MAX_MORALE (a mod's 0.8 keeps more).
		{
			const auto picked = [](double cap) {
				preview_catalog catalog;
				if(cap > 0) catalog.defines.values["NMilitary.UNIT_TYPE_CHANGE_MAX_MORALE"] = cap;
				const auto unit = [](char const* key, char const* kind, char const* type, float pips) {
					preview_unit_type u;
					u.key = key; u.kind = kind; u.unit_type = type;
					u.pips[1] = pips;
					return u;
				};
				catalog.unit_types = {unit("a_inf", "infantry", "western", 4), unit("b_inf", "infantry", "western", 5), unit("c_inf", "infantry", "western", 4),
					unit("d_art", "artillery", "", 3), unit("e_inf", "infantry", "eastern", 9)};
				catalog.technologies[2].resize(2);
				catalog.technologies[2][0].enables = {"a_inf"};
				catalog.technologies[2][1].enables = {"b_inf", "c_inf", "d_art", "e_inf"};
				catalog.countries.resize(2);
				auto& c = catalog.countries[1];
				c.owned = true;
				c.unit_type_key = "western";
				c.historical_units = {"c_inf"};
				c.unit_keys[0] = "a_inf";
				c.tech[2] = 1;
				preview_army army;
				army.owner = 1;
				army.units.push_back({0, 1.f, 3.f, 0, 1});
				catalog.armies.push_back(army);
				preview_ai_pick_units(catalog, 1);
				return std::tuple{c.unit_keys[0], c.unit_keys[2], catalog.unit_types[catalog.armies[0].units[0].type].key, catalog.armies[0].units[0].morale};
			};
			const auto [inf, art, regiment, morale] = picked(0);
			expect(inf == "c_inf" && art == "d_art" && regiment == "c_inf" && std::abs(morale - 0.51f) < 1e-6f,
				"The AI's unit pick is not the historical unit on equal-plus-two score, or the regiments did not follow at 0.51 morale");
			expect(std::abs(std::get<3>(picked(0.8)) - 0.8f) < 1e-6f, "A mod's UNIT_TYPE_CHANGE_MAX_MORALE did not change the morale cap");
		}
		// The AI's army mix (FUN_14016b600) and the kind it recruits (FUN_14016c6d0).
		{
			const auto make = [](preview_catalog& catalog, unsigned tech) {
				const auto unit = [](char const* key, char const* kind) { preview_unit_type u; u.key = key; u.kind = kind; return u; };
				catalog.unit_types = {unit("art", "artillery"), unit("cav", "cavalry"), unit("inf", "infantry")};
				catalog.technologies[2].resize(20);
				catalog.countries.resize(2);
				auto& c = catalog.countries[1];
				c.owned = true;
				c.unit_keys = {"inf", "cav", "art"};
				c.start_modifiers["cav_to_inf_ratio"] = 0.5;
				c.tech[2] = tech;
				c.economy.land_force_limit = 20;
			};
			const auto shares = [&](unsigned tech, double fraction, double post) {
				preview_catalog catalog;
				make(catalog, tech);
				if(fraction > 0) catalog.defines.values["NAI.ARTILLERY_FRACTION"] = fraction;
				return preview_ai_force_shares(catalog, 1, 10, post);
			};
			// No combat width: the cavalry share is y = 100 x 0.4 x 2.5 = 100 (equal pips, costs 10 and 25), less 20.
			expect(shares(10, 0, 1000) == std::array<int, 3>{690, 60, 250} && shares(11, 0, 1000) == std::array<int, 3>{460, 40, 500},
				"The AI's army mix is not 25% artillery doubled from technology 11");
			expect(shares(11, 0.1, 1000)[2] == 200, "A mod's ARTILLERY_FRACTION did not change the AI's artillery share");
			const auto tight = shares(11, 0, 0.5);
			expect(tight[2] < 500 && tight[0] > 460 && tight[0] + tight[1] + tight[2] >= 998, "A tight army post did not cut the dear kinds' shares");
			preview_catalog catalog;
			make(catalog, 11);
			const std::array<int, 3> mix{300, 200, 500}; // wanted at force limit 20: 6 infantry, 4 cavalry, 10 artillery
			expect(preview_ai_recruit_kind(catalog, 1, {0, 0, 0}, mix, 100, false) == 0 && preview_ai_recruit_kind(catalog, 1, {3, 0, 0}, mix, 100, false) == 1,
				"The first regiments are not infantry and then one cavalry");
			expect(preview_ai_recruit_kind(catalog, 1, {6, 2, 0}, mix, 100, false) == 2, "Artillery under half its number is not recruited");
			expect(preview_ai_recruit_kind(catalog, 1, {6, 2, 0}, mix, 26, false) == 1, "Priced-out artillery does not fall back to cavalry under its number");
		}
		// The poster's fabrication score (FUN_140129b60): the usage factor holds a repeated claim back unless the spy
		// network with the owner is full.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
			catalog.owners = {0, 2};
			catalog.countries[1].ai_action_uses = {{"fabricate_claim", 2.0f}};
			const preview_fabricate_choice fab{1, 100000};
			catalog.countries[1].spy_networks = {{2u, 9999}};
			const int partial = preview_ai_fabricate_post_score(catalog, 1, fab);
			catalog.countries[1].spy_networks = {{2u, 10000}};
			const int full = preview_ai_fabricate_post_score(catalog, 1, fab);
			expect(partial == 25 && full == 100, "The fabrication's usage factor does not follow the spy network (expected 25 and 100)");
		}
		// The AI's development pick: a 9-development province costing the base qualifies at threshold 330 (s = 0.5 in
		// fixed point after the x 0.5) and not at 1000; the mod's DEVELOPMENT_CAP_BASE 2 / _MULT 0 cap it out.
		const auto pick = [](preview_defines const& defines, int threshold) {
			preview_catalog catalog;
			catalog.defines = defines;
			catalog.countries.resize(2);
			catalog.countries[1].owned = true;
			catalog.owners = {0, 1};
			catalog.province_profiles.resize(2);
			catalog.province_profiles[1].kind = preview_province_kind::land;
			catalog.province_profiles[1].development = {3, 3, 3};
			return preview_ai_development_pick(catalog, 1, 0, threshold);
		};
		expect(pick(vanilla_defines, 1000) == 0, "A province costing the base must not pass the development threshold 1000");
		expect(pick(vanilla_defines, 330) == 1, "A province costing the base must pass the development threshold 330");
		expect(pick(mod_defines, 330) == 0, "Modded DEVELOPMENT_CAP_BASE / _MULT did not cap the AI's development pick");
		// The AI's alliance offer (FUN_14039d260 x DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT, at least BREAK_SCORE when
		// positive): two equal AI countries without allies. MIN_RELATIONS_TO_ALLY above their opinion rules it out.
		const auto offer = [](preview_defines const& defines, int* acceptance) {
			preview_catalog catalog;
			catalog.defines = defines;
			catalog.countries.resize(3);
			catalog.countries[1].tag = "AAA"; catalog.countries[2].tag = "BBB";
			for(unsigned c : {1u, 2u}) {
				catalog.countries[c].owned = true;
				catalog.countries[c].military.discipline = 1.0;
				catalog.countries[c].military.military_tactics = 0.5;
				catalog.countries[c].economy.max_manpower = 10000.0;
				catalog.countries[c].economy.land_force_limit = 10.0;
				catalog.countries[c].start_modifiers["diplomatic_upkeep"] = 4.0;
			}
			preview_threat_map m;
			m.provinces.assign(3, 1);
			m.ports.assign(3, 0);
			m.borders.resize(3);
			m.strength.assign(3, 1000 << 15);
			const preview_alliance_context x{&m};
			if(acceptance) *acceptance = preview_ai_alliance_acceptance(catalog, x, 1, 2);
			return preview_ai_alliance_offer(catalog, x, 1, 2);
		};
		int accept = 0;
		const int base_offer = offer(vanilla_defines, &accept);
		expect(accept > 0, "Two equal AI countries without allies must lean towards an alliance");
		expect(base_offer == std::max(30, accept * 3), "Base alliance offer = acceptance x 3, at least the break score");
		expect(offer(mod_defines, nullptr) == std::max(30, accept * 5), "Modded DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT did not change the offer");
		{
			auto strict = vanilla_defines;
			strict.values["NDiplomacy.MIN_RELATIONS_TO_ALLY"] = 150.0;
			expect(offer(strict, nullptr) < 0, "MIN_RELATIONS_TO_ALLY above the opinion must rule the alliance out");
		}
		// The AI's rivals: the number it keeps (half its candidates, at most NUM_POSSIBLE_RIVALS) and whom a subject may
		// rival (the subject types' can_rival, copy_from applied, through the mod overlay).
		{
			const auto rivals_kept = [](preview_defines const& defines) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(8);
				for(unsigned c = 1; c < 8; ++c) catalog.countries[c].owned = true;
				for(unsigned b = 2; b < 8; ++b) catalog.countries[1].ai_rival_candidates.emplace_back(b, 100 + int(b));
				preview_threat_map m;
				m.provinces.assign(8, 1);
				m.ports.assign(8, 0);
				preview_rival_context x{&m};
				x.rivaled_by.assign(8, {});
				std::mt19937 dice{1};
				preview_ai_rivals_initial(catalog, x, 1, dice);
				return catalog.countries[1].rivals.size();
			};
			expect(rivals_kept(vanilla_defines) == 3, "An AI with six rival candidates must keep three rivals");
			expect(rivals_kept(mod_defines) == 1, "Modded NUM_POSSIBLE_RIVALS did not change the number of rivals");
			const auto may_rival = [](DataFiles const& files, std::string const& type_a, std::string const& type_b, bool same_overlord) {
				preview_catalog catalog;
				read_preview_subject_relation_rules(files, catalog.subject_relations_allowed);
				catalog.countries.resize(5);
				// 1 and 2 are overlords; 3 is a subject of 1; 4 is a subject of 1 or 2 (or independent for an empty type).
				catalog.countries[3].overlord = 1; catalog.countries[3].subject_type = type_a;
				if(!type_b.empty()) { catalog.countries[4].overlord = same_overlord ? 1 : 2; catalog.countries[4].subject_type = type_b; }
				return preview_rival_allowed(catalog, 3, 4);
			};
			expect(may_rival(base_game, "tributary_state", "", false) && !may_rival(base_game, "vassal", "", false) &&
				may_rival(base_game, "tributary_state", "tributary_state", true) && !may_rival(base_game, "vassal", "vassal", true),
				"Base can_rival: tributaries rival independent nations and each other, vassals no one");
			expect(!may_rival(modded, "tributary_state", "", false) && may_rival(modded, "vassal", "vassal", true) &&
				!may_rival(modded, "vassal", "vassal", false), "Modded can_rival (with copy_from) did not change whom subjects may rival");
		}
		// Royal marriages: two monarchies of one culture group, neutral to each other, accept at 5 (-20 neutral, +20 culture
		// group, +5 religion); without a relation the score is 5 x MULT x 0.25, at least the break score 30.
		{
			const auto marriage = [](preview_defines const& defines) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				for(unsigned c : {1u, 2u}) {
					catalog.countries[c].owned = true;
					catalog.countries[c].gov_royal_marriage = true;
					catalog.countries[c].culture_group_key = "group";
					catalog.countries[c].religion_key = "faith";
					catalog.countries[c].start_modifiers["diplomatic_upkeep"] = 4.0;
				}
				preview_threat_map m;
				m.provinces.assign(3, 1);
				const preview_alliance_context x{&m};
				return std::pair{preview_ai_marriage_acceptance(catalog, x, 2, 1), preview_ai_marriage_score(catalog, x, 1, 2)};
			};
			expect(marriage(vanilla_defines) == std::pair{5, 30}, "Base royal marriage: acceptance 5, score at the break score");
			expect(marriage(mod_defines).second == 50, "Modded DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT did not change the marriage score");
		}
		// Improving relations (FUN_140a73ad0): the rate rounded up (3.05 -> 4 with reputation 1), half the other way, up
		// to the improved_relation modifier's max and max_in_other_direction.
		{
			preview_catalog catalog;
			catalog.countries.resize(3);
			for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
			catalog.countries[1].start_modifiers["diplomatic_reputation"] = 1.0;
			catalog.opinion_modifiers["improved_relation"] = {0, -1, -200, 10, 20, 3, 3.0};
			const bool done_first = preview_improve_relation_step(catalog, 1, 2, true);
			expect(!done_first && preview_improved_relation(catalog, 2, 1) == 4.0 && preview_improved_relation(catalog, 1, 2) == 2.0,
				"Improving relations: a first step of 4 for the target and 2 back");
			preview_improve_relation_step(catalog, 1, 2, false);
			const bool done = preview_improve_relation_step(catalog, 1, 2, false);
			expect(done && preview_improved_relation(catalog, 2, 1) == 10.0 && preview_improved_relation(catalog, 1, 2) == 3.0,
				"Improving relations must stop at the modifier's max and max_in_other_direction");
		}
		// Coalitions: a country holding 40 aggressive expansion against another is outraged only when the threshold is
		// above -40 (the mod's -30); leaving a two-member coalition dissolves it.
		{
			const auto outraged = [](preview_defines const& defines) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				for(unsigned c : {1u, 2u}) catalog.countries[c].owned = true;
				catalog.opinion_modifiers["aggressive_expansion"] = {0, -1, -1000, 200, 0, 0, 2.0};
				catalog.countries[1].opinions.push_back({2, "aggressive_expansion", -40.0, INT_MAX});
				return preview_ai_outraged(catalog, 1, 2, nullptr);
			};
			expect(!outraged(vanilla_defines), "40 aggressive expansion must not outrage at AE_COALITION_THRESHOLD -50");
			expect(outraged(mod_defines), "Modded AE_COALITION_THRESHOLD did not change the outraged attitude");
			preview_catalog catalog;
			catalog.countries.resize(4);
			for(unsigned c : {1u, 2u, 3u}) catalog.countries[c].owned = true;
			preview_coalition_join(catalog, 1, 3);
			preview_coalition_join(catalog, 2, 3);
			expect(catalog.countries[3].coalition_members.size() == 2, "Two members must be in the coalition");
			preview_coalition_leave(catalog, 1);
			expect(catalog.countries[3].coalition_members.empty() && !catalog.countries[2].coalition_target,
				"A coalition left with one member must dissolve (FUN_1402c6300)");
		}
		// Vassalization in peace: the receiver (1) is far stronger than the loser (2); the item is worth
		// PEACE_TERMS_VASSAL_BASE_MULT x PEACE_TERMS_BASE_SCORE with a domineering attitude or a war goal listing
		// po_become_vassal, and nothing otherwise.
		{
			const auto value = [](preview_defines const& defines, bool domineering, bool goal) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(3);
				catalog.province_profiles.resize(3);
				catalog.owners = {0, 1, 2};
				catalog.controllers = {0, 1, 2};
				catalog.province_profiles[1].development = {10, 10, 10};
				catalog.province_profiles[2].development = {1, 1, 1};
				for(unsigned c : {1u, 2u}) { catalog.countries[c].owned = true; catalog.countries[c].military.military_tactics = 1; }
				catalog.countries[1].economy.max_manpower = 50000;
				catalog.countries[1].economy.land_force_limit = 30;
				if(domineering) catalog.countries[1].ai_domineering.push_back(2);
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				if(goal) {
					preview_catalog::wargoal_type g;
					g.become_vassal = true;
					catalog.wargoal_types["synthetic_vassal_goal"] = g;
					war.war_goal = "synthetic_vassal_goal";
				}
				return preview_ai_vassal_term_value(catalog, war, 1, 2, true);
			};
			expect(value(vanilla_defines, true, false) == 5000.0, "A domineering receiver must value vassalization at 500 x 10");
			expect(value(vanilla_defines, false, false) == 0.0, "Without domineering or the war goal's option vassalization is worth nothing");
			expect(value(vanilla_defines, false, true) == 5000.0, "A war goal with po_become_vassal must allow vassalization");
			expect(value(mod_defines, true, false) == 500.0, "Modded PEACE_TERMS_VASSAL_BASE_MULT did not change the vassalize value");
		}
		// Defines that were literals: the truce length and the military simulation's rules come from the overlay.
		{
			preview_catalog vanilla, modded_catalog;
			vanilla.defines = vanilla_defines;
			modded_catalog.defines = mod_defines;
			expect(preview_truce_months(vanilla, 0) == 61 && preview_truce_months(modded_catalog, 0) == 37,
				"Modded TRUCE_YEARS did not change the truce length");
			expect(preview_military_sim_rules::from(vanilla_defines).siege_win == 20 && preview_military_sim_rules::from(mod_defines).siege_win == 15,
				"Modded SIEGE_WIN did not reach the siege rules");
			// The fort AI (FUN_1401174d0): FORT_CAPITAL_DESIRE is a whole-number define, so the base game's 0.5 adds nothing
			// and no fort beats the spender's 0.01; the mod's 2 adds 2 x 2 x 1000 to the capital's sum (value 4.48 x 1.5 /
			// 200 = 0.0336).
			const auto fort_pick = [](preview_defines const& defines) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				catalog.countries[1].capital = 2;
				catalog.owners = {0, 1, 1};
				catalog.controllers = {0, 1, 1};
				catalog.province_profiles.resize(3);
				for(uint16_t p = 1; p < 3; ++p) {
					catalog.province_profiles[p].original_id = p;
					catalog.province_profiles[p].development = {4, 3, 3};
					catalog.province_profiles[p].building_slots = 2;
				}
				catalog.province_profiles[2].fort_level = 1; // capital_city
				catalog.neighbors = {{}, {2}, {1}};
				preview_catalog::building_def fort;
				fort.key = "synthetic_fort";
				fort.cost = 200;
				fort.months = 1;
				fort.influencing_fort = true;
				fort.unlock_tree = 2;
				fort.modifiers = {{"fort_level", 2.0}};
				catalog.building_defs.push_back(fort);
				double best = 0.01;
				int b = -1;
				uint16_t p = 0;
				preview_ai_fort_choice(catalog, 1, 1444, best, b, p);
				return b < 0 ? 0 : int(p);
			};
			expect(fort_pick(vanilla_defines) == 0, "With FORT_CAPITAL_DESIRE read as a whole number (0) no fort should beat the threshold");
			expect(fort_pick(mod_defines) == 2, "Modded FORT_CAPITAL_DESIRE did not make the AI fortify its capital");
			// The ledger: a building with the fort flag is fort construction (expense slot 13), any other building slot 14.
			{
				preview_catalog catalog;
				catalog.countries.resize(2);
				catalog.countries[1].owned = true;
				catalog.countries[1].military.treasury = 1000;
				catalog.owners = {0, 1, 1};
				catalog.province_profiles.resize(3);
				for(auto& pp : catalog.province_profiles) pp.building_slots = 2;
				preview_catalog::building_def fort, temple;
				fort.key = "mod_fort"; fort.cost = 200; fort.months = 1; fort.influencing_fort = true; fort.unlock_tree = 2;
				temple.key = "mod_temple"; temple.cost = 100; temple.months = 1; temple.unlock_tree = 2;
				catalog.building_defs = {fort, temple};
				auto const& m = catalog.countries[1].military;
				expect(preview_start_building(catalog, 1, 1, 0) && m.expense_book[13] == 200 && m.expense_book[14] == 0, "a fort building is booked as fort construction");
				expect(preview_start_building(catalog, 2, 1, 1) && m.expense_book[14] == 100 && m.expense_book[13] == 200, "another building is booked as a building");
			}
			// The assault day (FUN_14023ce40): a level-1 fort's 1,000 men against 10 infantry, both dice 4 with a breach.
			// Width min(10,000, 1,000 x 5) = 5,000; a = d = 25 + 25 x 6 = 175. Garrison loss 5,000 x 175 x 0.05 (in the
			// exe's truncating thousandths, 8 per thousand) = 40 men; attacker loss 1,000 x 0.175 = 175 men, 35 for each of
			// the first five regiments (their men reach the width); the outnumbered garrison loses 0.175 morale.
			{
				preview_catalog catalog;
				catalog.sim_rules = preview_military_sim_rules::from(catalog.defines);
				catalog.countries.resize(3);
				catalog.countries[1].owned = catalog.countries[2].owned = true;
				catalog.owners = {0, 1, 2};
				catalog.controllers = {0, 1, 2};
				catalog.province_profiles.resize(3);
				catalog.province_profiles[2].fort_level = 1;
				catalog.neighbors = {{}, {2}, {1}};
				preview_unit_type infantry;
				infantry.key = "synthetic_infantry";
				infantry.kind = "infantry";
				catalog.unit_types.push_back(infantry);
				preview_army army;
				army.owner = 1;
				army.location = 2;
				army.units.assign(10, preview_regiment{0, 1.f, 3.f});
				catalog.armies.push_back(army);
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				catalog.wars.push_back(war);
				std::mt19937 dice(1);
				preview_advance_sieges(catalog, dice);
				expect(catalog.sieges.size() == 1 && std::abs(catalog.sieges[0].garrison - 1000.0) < 1e-9, "the assault test's siege did not start with 1,000 men");
				auto& s = catalog.sieges[0];
				s.assaulting = true;
				s.breaches = 1;
				s.garrison_morale = 1000;
				s.assault_day = 1;
				s.attacker_die = s.defender_die = 4;
				preview_advance_sieges(catalog, dice);
				auto const& units = catalog.armies[0].units;
				expect(std::abs(catalog.sieges[0].garrison - 960.0) < 1e-6 && catalog.sieges[0].garrison_morale == 825,
					"the assault did not cost the garrison 40 men and 0.175 morale");
				expect(units.size() == 10 && std::abs(units[4].strength - .965f) < 1e-5f && std::abs(units[5].strength - 1.f) < 1e-6f &&
					std::abs(units[0].morale - 2.825f) < 1e-5f && std::abs(units[5].morale - 3.f) < 1e-6f,
					"the assault did not cost the first five regiments 35 men and 0.175 morale each");
			}
			// The AI's assault (FUN_140156a10): 10 infantry at full morale against a breached fort's 400 men at 1.0 morale
			// score 1,500 x 1000 / 560 + 200 = 2,878 > 1,499, so it assaults and pays PS_ASSAULT from its short-term pool;
			// with 4,000 enemy men next door (above its 10,000 / 4,000) it does not.
			for(const bool threatened : {false, true}) {
				preview_catalog catalog;
				catalog.sim_rules = preview_military_sim_rules::from(catalog.defines);
				catalog.countries.resize(3);
				catalog.countries[1].owned = catalog.countries[2].owned = true;
				catalog.countries[1].military.land_morale = 3;
				catalog.countries[1].military.power[2] = 50;
				catalog.countries[1].ai_pool[2] = 20;
				catalog.owners = {0, 1, 2, 2};
				catalog.controllers = {0, 1, 2, 2};
				catalog.province_profiles.resize(4);
				catalog.province_profiles[2].fort_level = 1;
				catalog.neighbors = {{}, {2}, {1, 3}, {2}};
				preview_unit_type infantry;
				infantry.key = "synthetic_infantry";
				infantry.kind = "infantry";
				catalog.unit_types.push_back(infantry);
				preview_army army;
				army.owner = 1;
				army.location = 2;
				army.units.assign(10, preview_regiment{0, 1.f, 3.f});
				catalog.armies.push_back(army);
				if(threatened) {
					preview_army enemy;
					enemy.owner = 2;
					enemy.location = 3;
					enemy.units.assign(4, preview_regiment{0, 1.f, 3.f});
					catalog.armies.push_back(enemy);
				}
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				catalog.wars.push_back(war);
				std::mt19937 dice(1);
				preview_advance_sieges(catalog, dice);
				auto& s = catalog.sieges.at(0);
				s.breaches = 1;
				s.garrison = 400;
				s.garrison_morale = 1000;
				const bool ordered = preview_ai_assaults(catalog, 1);
				if(threatened) expect(!ordered && !catalog.sieges[0].assaulting, "the AI assaulted with too many enemies next door");
				else expect(ordered && catalog.sieges[0].assaulting && catalog.countries[1].ai_pool[2] == 15 && catalog.countries[1].military.power[2] == 45,
					"the AI did not assault a weak breached fort, paying PS_ASSAULT from its pool");
			}
			// The siege phase (eu4.exe FUN_14023fce0): a level-2 fort besieged by 20 infantry falls when a phase's roll plus
			// bonus reaches SIEGE_WIN, so the mod's 15 takes it sooner than the base game's 20 over the same 200 seeds.
			const auto siege_days = [](preview_defines const& defines) {
				long total = 0;
				for(unsigned seed = 1; seed <= 200; ++seed) {
					preview_catalog catalog;
					catalog.defines = defines;
					catalog.sim_rules = preview_military_sim_rules::from(defines);
					catalog.countries.resize(3);
					catalog.countries[1].owned = catalog.countries[2].owned = true;
					catalog.owners = {0, 1, 2};
					catalog.controllers = {0, 1, 2};
					catalog.province_profiles.resize(3);
					catalog.province_profiles[2].fort_level = 2;
					catalog.neighbors = {{}, {2}, {1}};
					preview_unit_type infantry;
					infantry.key = "synthetic_infantry";
					infantry.kind = "infantry";
					catalog.unit_types.push_back(infantry);
					preview_army army;
					army.owner = 1;
					army.location = 2;
					army.units.resize(20);
					catalog.armies.push_back(army);
					preview_catalog::war war;
					war.attackers = {1};
					war.defenders = {2};
					catalog.wars.push_back(war);
					std::mt19937 dice(seed);
					int day = 1;
					for(; day <= 3650 && preview_advance_sieges(catalog, dice).empty(); ++day) { }
					total += day;
				}
				return total;
			};
			expect(siege_days(mod_defines) < siege_days(vanilla_defines), "Modded SIEGE_WIN did not shorten the sieges");
			// A human besieger hears SIEGEOVER with the siege's length (days since it began) and its reason.
			{
				preview_catalog catalog;
				catalog.defines = vanilla_defines;
				catalog.sim_rules = preview_military_sim_rules::from(vanilla_defines);
				catalog.countries.resize(3);
				catalog.countries[1].owned = catalog.countries[2].owned = true;
				catalog.countries[2].name = L"Bland";
				catalog.player = 1;
				catalog.owners = {0, 1, 2};
				catalog.controllers = {0, 1, 2};
				catalog.names = {L"", L"Home", L"Fort"};
				catalog.province_profiles.resize(3);
				catalog.province_profiles[2].fort_level = 2;
				catalog.neighbors = {{}, {2}, {1}};
				preview_unit_type infantry;
				infantry.key = "synthetic_infantry";
				infantry.kind = "infantry";
				catalog.unit_types.push_back(infantry);
				preview_army army;
				army.owner = 1;
				army.location = 2;
				army.units.resize(20);
				catalog.armies.push_back(army);
				preview_catalog::war war;
				war.attackers = {1};
				war.defenders = {2};
				catalog.wars.push_back(war);
				catalog.message_types["SIEGEOVER"] = {true, true, "cat_combat", "combat"};
				catalog.event_texts["SIEGEOVER_LOG"] = L"We $RESULT$ the $NAME$.";
				catalog.event_texts["SIEGEOVER_1"] = L"The $NAME$ is Over!";
				catalog.event_texts["RESULT_WON"] = L"won";
				catalog.event_texts["SIEGE_DEFEAT"] = L"hunger and disease.";
				std::mt19937 dice(7);
				catalog.today = preview_day(100);
				int day = 0;
				for(; day < 3650 && preview_advance_sieges(catalog, dice).empty(); ++day) catalog.today = preview_day(101 + day);
				expect(!catalog.message_log.empty() && catalog.message_log.back().text == L"We won the Siege of Fort." && catalog.message_popups.size() == 1,
					"A won siege did not tell the human besieger");
				const auto token = [&](std::wstring_view key) {
					for(auto const& [k, v] : catalog.message_popups[0].tokens) if(k == key) return v;
					return std::wstring{};
				};
				expect(token(L"$TIME$") == std::to_wstring(day) && token(L"$REASON$") == L"hunger and disease." && catalog.message_popups[0].other == 2,
					"SIEGEOVER's popup lacks the siege's length, reason or the loser");
			}
			// The declaration check (FUN_140508db0): no war before DAYS_TO_DECLARE_WAR (30; the mod's 10), none under a
			// regency, on a country a guarantees, on a subject of a's ally, or on a co-belligerent.
			const auto may_declare = [](preview_defines const& defines, unsigned today, int setup) {
				preview_catalog catalog;
				catalog.defines = defines;
				catalog.countries.resize(5);
				for(auto& k : catalog.countries) k.owned = true;
				catalog.today = preview_day(today);
				if(setup == 1) catalog.countries[1].regency = true;
				if(setup == 2) catalog.countries[2].guaranteed_by = {1};
				if(setup == 3) { catalog.countries[2].overlord = 3; catalog.countries[1].allies = {3}; }
				if(setup == 4) { preview_catalog::war w; w.attackers = {1, 2}; w.defenders = {4}; catalog.wars.push_back(w); }
				return preview_ai_can_declare(catalog, 1, 2);
			};
			expect(!may_declare(vanilla_defines, 20, 0) && may_declare(mod_defines, 20, 0) && may_declare(vanilla_defines, 40, 0),
				"Modded DAYS_TO_DECLARE_WAR did not change when the first war may be declared");
			expect(!may_declare(vanilla_defines, 400, 1) && !may_declare(vanilla_defines, 400, 2) && !may_declare(vanilla_defines, 400, 3) &&
				!may_declare(vanilla_defines, 400, 4), "The declaration check let a regency, a guarantor, an overlord's ally or a co-belligerent declare");
			{
				// The poster's usage factor (FUN_140129b60 / FUN_1404ea820): (1 - uses / 4n)^2, each send adds 1 and scales the
				// counts by 4n / (4n + 1).
				preview_country k;
				const int first = preview_ai_action_usage_factor(k, "fabricate_claim");
				preview_ai_action_used(k, "fabricate_claim");
				const int second = preview_ai_action_usage_factor(k, "fabricate_claim");
				preview_ai_action_used(k, "fabricate_claim");
				const int third = preview_ai_action_usage_factor(k, "fabricate_claim");
				expect(first == 1000 && second == 640 && third == 410, "The diplomatic action usage factor does not fall as eu4.exe's does");
			}
			expect(preview_recruit_days(vanilla, 0) == 60 && preview_recruit_days(modded_catalog, 0) == 45,
				"Modded INFANTRY_TIME did not change the recruitment time");
			expect(preview_recruit_men(vanilla, 3) == 200.0 && preview_recruit_men(modded_catalog, 3) == 120.0 && preview_recruit_men(modded_catalog, 0) == 1000.0,
				"Modded HEAVY_SHIP_SAILORS_COST did not change a heavy ship's crew");
		}
		std::cout << "Modded gameplay defines (namespaces, comments, overrides, difficulty files, replace_path) and the trust "
			"purchase, claim cost, lucky nations, casus belli triggers, AI peace demands, development pick, alliance offer, rivals, subject rival rules, "
			"royal marriage score, improve relations, coalitions, the neighbour technology bonus, vassalization, forts, sieges, the declaration check, spy networks and offensive calls under them passed\n";
		return 0;
	} catch(std::exception const& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
