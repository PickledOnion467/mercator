#include <fstream>
#include <cstring>
#include "catch.hpp"
#include "parsers_declarations.hpp"
#include "dcon_generated.hpp"
#include "nations.hpp"
#include "container_types.hpp"
#include "system_state.hpp"
#include "serialization.hpp"
#include "prng.hpp"
#include "effects.hpp"
#include "triggers.hpp"

TEST_CASE("prng_simple", "[determinism]") {
	std::unique_ptr<sys::state> game_state = std::make_unique<sys::state>(); // too big for the stack
	game_state->game_seed = 64273;
	game_state->current_date.value = 49963;
	auto r1 = rng::get_random(*game_state, ~uint32_t(0x6a3f));
	auto r2 = rng::get_random(*game_state, ~uint32_t(0x6a3f));
	REQUIRE(r1 == r2);
}

TEST_CASE("prng_low_entropy", "[determinism]") {
	std::unique_ptr<sys::state> game_state = std::make_unique<sys::state>(); // too big for the stack
	game_state->game_seed = 1;
	game_state->current_date.value = 1;
	auto r1 = rng::get_random(*game_state, 1);
	auto r2 = rng::get_random(*game_state, 1);
	REQUIRE(r1 == r2);
}

#define UNOPTIMIZABLE_FLOAT(name, value) \
	char name##_storage[sizeof(float)]; \
	new (&name##_storage) float(value); \
	const float *name##_p = std::launder(reinterpret_cast<const float*>(&name##_storage)); \
	const float name = *name##_p;

TEST_CASE("fp_mul", "[determinism]") {
	UNOPTIMIZABLE_FLOAT(f1, 2.f);
	UNOPTIMIZABLE_FLOAT(f2, 4.f);
	REQUIRE(f1 * f2 == 8.f);
	REQUIRE(f2 / f1 == 2.f);
}
TEST_CASE("fp_fmadd", "[determinism]") {
	UNOPTIMIZABLE_FLOAT(f1, 1.f);
	UNOPTIMIZABLE_FLOAT(f2, 2.f);
	UNOPTIMIZABLE_FLOAT(f3, 3.f);
	UNOPTIMIZABLE_FLOAT(f4, 4.f);

	float fmadd_1 = f1 * f2 + f3 * f4; //equation
	float fmadd_2 = f3 * f4 + f1 * f2; //reverse products
	float fmadd_3 = f1 * (f2 + (f3 * f4) / f1); //factorization by f1
	float fmadd_4 = f2 * (f1 + (f3 * f4) / f2); //factorization by f2
	float fmadd_5 = f3 * ((f1 * f2) / f3 + f4); //factorization by f3
	float fmadd_6 = f4 * ((f1 * f2) / f4 + f3); //factorization by f4

	REQUIRE(fmadd_1 == Approx(fmadd_2));
	REQUIRE(fmadd_1 == Approx(fmadd_3));
	REQUIRE(fmadd_1 == Approx(fmadd_4));
	REQUIRE(fmadd_1 == Approx(fmadd_5));
	REQUIRE(fmadd_1 == Approx(fmadd_6));
}

TEST_CASE("fp_fprec", "[determinism]") {
	UNOPTIMIZABLE_FLOAT(f1, 2.f);
	UNOPTIMIZABLE_FLOAT(f2, 4.f);
	UNOPTIMIZABLE_FLOAT(f3, 3.f);

	float fprec_1 = f1 * f2 / f3; //equation
	float fprec_2 = (f1 * f2) / f3; //same
	float fprec_3 = f1 * (f2 / f3); //same
	float fprec_4 = (f1 / f3) * f2; //same

	REQUIRE(fprec_1 == Approx(fprec_2));
	REQUIRE(fprec_1 == Approx(fprec_3));
	REQUIRE(fprec_1 == Approx(fprec_4));
}

TEST_CASE("math_fns", "[determinism]") {
	for(float k = 1.f; k <= 128.f; k += 1.f) {
		UNOPTIMIZABLE_FLOAT(f1, k);
		REQUIRE(math::sqrt(f1) == Approx(std::sqrt(f1)).margin(0.01f));
	}
	for(float k = -1.f; k <= 1.f; k += 0.01f) {
		UNOPTIMIZABLE_FLOAT(f1, k);
		REQUIRE(math::acos(f1) == Approx(std::acos(f1)).margin(0.018f));
	}
	for(float k = -math::pi; k <= math::pi; k += 0.01f) {
		UNOPTIMIZABLE_FLOAT(f1, k);
		REQUIRE(math::sin(f1) == Approx(std::sin(f1)).margin(0.01f));
		REQUIRE(math::cos(f1) == Approx(std::cos(f1)).margin(0.01f));
	}
}

#undef UNOPTIMIZABLE_FLOAT

void compare_game_states(sys::state& ws1, sys::state& ws2) {
	auto ymd = ws1.current_date.to_ymd(ws1.start_date);
	INFO(ymd.year << "." << ymd.month << "." << ymd.day);

	auto tmp1 = std::unique_ptr<uint8_t[]>(new uint8_t[sizeof_save_section(ws1)]);
	write_save_section(tmp1.get(), ws1);
	auto tmp2 = std::unique_ptr<uint8_t[]>(new uint8_t[sizeof_save_section(ws2)]);
	write_save_section(tmp2.get(), ws1);
	REQUIRE(sizeof_save_section(ws1) == sizeof_save_section(ws2));
	REQUIRE(std::memcmp(tmp1.get(), tmp2.get(), sizeof_save_section(ws1)) == 0);
}

void checked_pop_update(sys::state& ws) {
	auto ymd_date = ws.current_date.to_ymd(ws.start_date);
	auto month_start = sys::year_month_day{ymd_date.year, ymd_date.month, uint16_t(1)};
	auto next_month_start = sys::year_month_day{ymd_date.year, uint16_t(ymd_date.month + 1), uint16_t(1)};
	auto const days_in_month = uint32_t(sys::days_difference(month_start, next_month_start));

	// pop update:
	static demographics::ideology_buffer idbuf(ws);
	static demographics::issues_buffer isbuf(ws);
	static demographics::promotion_buffer pbuf;
	static demographics::assimilation_buffer abuf;
	static demographics::migration_buffer mbuf;
	static demographics::migration_buffer cmbuf;
	static demographics::migration_buffer imbuf;

	idbuf = demographics::ideology_buffer(ws);
	isbuf = demographics::issues_buffer(ws);

	// calculate complex changes in parallel where we can, but don't actually apply the results
	// instead, the changes are saved to be applied only after all triggers have been evaluated
	concurrency::parallel_for(0, 7, [&](int32_t index) {
		switch(index) {
		case 0:
		{
			auto o = uint32_t(ymd_date.day);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_ideologies(ws, o, days_in_month, idbuf);
			break;
		}
		case 1:
		{
			auto o = uint32_t(ymd_date.day + 1);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_issues(ws, o, days_in_month, isbuf);
			break;
		}
		case 2:
		{
			auto o = uint32_t(ymd_date.day + 6);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_type_changes(ws, o, days_in_month, pbuf);
			break;
		}
		case 3:
		{
			auto o = uint32_t(ymd_date.day + 7);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_assimilation(ws, o, days_in_month, abuf);
			break;
		}
		case 4:
		{
			auto o = uint32_t(ymd_date.day + 8);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_internal_migration(ws, o, days_in_month, mbuf);
			break;
		}
		case 5:
		{
			auto o = uint32_t(ymd_date.day + 9);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_colonial_migration(ws, o, days_in_month, cmbuf);
			break;
		}
		case 6:
		{
			auto o = uint32_t(ymd_date.day + 10);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_immigration(ws, o, days_in_month, imbuf);
			break;
		}
		}
	});

	// apply in parallel where we can
	concurrency::parallel_for(0, 7, [&](int32_t index) {
		switch(index) {
		case 0:
		{
			auto o = uint32_t(ymd_date.day + 0);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::apply_ideologies(ws, o, days_in_month, idbuf);
			break;
		}
		case 1:
		{
			auto o = uint32_t(ymd_date.day + 1);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::apply_issues(ws, o, days_in_month, isbuf);
			break;
		}
		case 2:
		{
			auto o = uint32_t(ymd_date.day + 2);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_militancy(ws, o, days_in_month);
			break;
		}
		case 3:
		{
			auto o = uint32_t(ymd_date.day + 3);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_consciousness(ws, o, days_in_month);
			break;
		}
		case 4:
		{
			auto o = uint32_t(ymd_date.day + 4);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_literacy(ws, o, days_in_month);
			break;
		}
		case 5:
		{
			auto o = uint32_t(ymd_date.day + 5);
			if(o >= days_in_month)
				o -= days_in_month;
			demographics::update_growth(ws, o, days_in_month);
			break;
		}
		case 6:
			province::ve_for_each_land_province(ws,
					[&](auto ids) { ws.world.province_set_daily_net_migration(ids, ve::fp_vector{}); });
			break;
		case 7:
			province::ve_for_each_land_province(ws,
					[&](auto ids) { ws.world.province_set_daily_net_immigration(ids, ve::fp_vector{}); });
			break;
		}
	});

	// because they may add pops, these changes must be applied sequentially
	{
		auto o = uint32_t(ymd_date.day + 6);
		if(o >= days_in_month)
			o -= days_in_month;
		demographics::apply_type_changes(ws, o, days_in_month, pbuf);
	}
	{
		auto o = uint32_t(ymd_date.day + 7);
		if(o >= days_in_month)
			o -= days_in_month;
		demographics::apply_assimilation(ws, o, days_in_month, abuf);
	}
	{
		auto o = uint32_t(ymd_date.day + 8);
		if(o >= days_in_month)
			o -= days_in_month;
		demographics::apply_internal_migration(ws, o, days_in_month, mbuf);
	}
	{
		auto o = uint32_t(ymd_date.day + 9);
		if(o >= days_in_month)
			o -= days_in_month;
		demographics::apply_colonial_migration(ws, o, days_in_month, cmbuf);
	}
	{
		auto o = uint32_t(ymd_date.day + 10);
		if(o >= days_in_month)
			o -= days_in_month;
		demographics::apply_immigration(ws, o, days_in_month, imbuf);
	}
}

void checked_single_tick(sys::state& ws1, sys::state& ws2) {
	// do update logic
	province::update_connected_regions(ws1);
	province::update_connected_regions(ws2);
	compare_game_states(ws1, ws2);
	province::update_cached_values(ws1);
	province::update_cached_values(ws2);
	compare_game_states(ws1, ws2);
	nations::update_cached_values(ws1);
	nations::update_cached_values(ws1);
	compare_game_states(ws1, ws2);

	ws1.current_date += 1;
	ws2.current_date += 1;

	auto ymd_date = ws1.current_date.to_ymd(ws1.start_date);

	diplomatic_message::update_pending(ws1);
	diplomatic_message::update_pending(ws2);
	compare_game_states(ws1, ws2);

	auto month_start = sys::year_month_day{ ymd_date.year, ymd_date.month, uint16_t(1) };
	auto next_month_start = sys::year_month_day{ ymd_date.year, uint16_t(ymd_date.month + 1), uint16_t(1) };
	auto const days_in_month = uint32_t(sys::days_difference(month_start, next_month_start));

	demographics::remove_size_zero_pops(ws1);
	demographics::remove_size_zero_pops(ws2);
	compare_game_states(ws1, ws2);

	// basic repopulation of demographics derived values
	demographics::regenerate_from_pop_data<true>(ws1);
	demographics::regenerate_from_pop_data<true>(ws2);
	compare_game_states(ws1, ws2);

	// values updates pass 1 (mostly trivial things, can be done in parallel)
	concurrency::parallel_for(0, 16, [&](int32_t index) {
		switch(index) {
		case 0:
			ai::refresh_home_ports(ws1);
			ai::refresh_home_ports(ws2);
			break;
		case 1:
			nations::update_research_points(ws1);
			nations::update_research_points(ws2);
			break;
		case 2:
			military::regenerate_land_unit_average(ws1);
			military::regenerate_land_unit_average(ws2);
			break;
		case 3:
			military::regenerate_ship_scores(ws1);
			military::regenerate_ship_scores(ws2);
			break;
		case 4:
			nations::update_industrial_scores(ws1);
			nations::update_industrial_scores(ws2);
			break;
		case 5:
			military::update_naval_supply_points(ws1);
			military::update_naval_supply_points(ws2);
			break;
		case 6:
			military::update_all_recruitable_regiments(ws1);
			military::update_all_recruitable_regiments(ws2);
			break;
		case 7:
			military::regenerate_total_regiment_counts(ws1);
			military::regenerate_total_regiment_counts(ws2);
			break;
		case 8:
			economy::update_rgo_employment(ws1);
			economy::update_rgo_employment(ws2);
			break;
		case 9:
			economy::update_factory_employment(ws1);
			economy::update_factory_employment(ws2);
			break;
		case 10:
			nations::update_administrative_efficiency(ws1);
			rebel::daily_update_rebel_organization(ws1);

			nations::update_administrative_efficiency(ws2);
			rebel::daily_update_rebel_organization(ws2);
			break;
		case 11:
			military::daily_leaders_update(ws1);
			military::daily_leaders_update(ws2);
			break;
		case 12:
			politics::daily_party_loyalty_update(ws1);
			politics::daily_party_loyalty_update(ws2);
			break;
		case 13:
			nations::daily_update_flashpoint_tension(ws1);
			nations::daily_update_flashpoint_tension(ws2);
			break;
		case 14:
			military::update_ticking_war_score(ws1);
			military::update_ticking_war_score(ws2);
			break;
		case 15:
			military::increase_dig_in(ws1);
			military::increase_dig_in(ws2);
			break;
		case 16:
			military::recover_org(ws1);
			military::recover_org(ws2);
			break;
		}
	});
	compare_game_states(ws1, ws2);

	economy::daily_update(ws1, true);
	economy::daily_update(ws2, true);
	compare_game_states(ws1, ws2);

	military::update_siege_progress(ws1);
	military::update_siege_progress(ws2);
	compare_game_states(ws1, ws2);
	military::update_movement(ws1);
	military::update_movement(ws2);
	compare_game_states(ws1, ws2);
	military::update_naval_battles(ws1);
	military::update_naval_battles(ws2);
	compare_game_states(ws1, ws2);
	military::update_land_battles(ws1);
	military::update_land_battles(ws2);
	compare_game_states(ws1, ws2);
	military::advance_mobilizations(ws1);
	military::advance_mobilizations(ws2);
	compare_game_states(ws1, ws2);

	event::update_events(ws1);
	event::update_events(ws2);
	compare_game_states(ws1, ws2);

	culture::update_research(ws1, uint32_t(ymd_date.year));
	culture::update_research(ws2, uint32_t(ymd_date.year));
	compare_game_states(ws1, ws2);

	nations::update_military_scores(ws1); // depends on ship score, land unit average
	nations::update_military_scores(ws2); // depends on ship score, land unit average
	compare_game_states(ws1, ws2);
	nations::update_rankings(ws1);				// depends on industrial score, military scores
	nations::update_rankings(ws2);				// depends on industrial score, military scores
	compare_game_states(ws1, ws2);
	nations::update_great_powers(ws1);		// depends on rankings
	nations::update_great_powers(ws2);		// depends on rankings
	compare_game_states(ws1, ws2);
	nations::update_influence(ws1);				// depends on rankings, great powers
	nations::update_influence(ws2);				// depends on rankings, great powers
	compare_game_states(ws1, ws2);

	province::update_colonization(ws1);
	province::update_colonization(ws2);
	compare_game_states(ws1, ws2);
	military::update_cbs(ws1); // may add/remove cbs to a nation
	military::update_cbs(ws2); // may add/remove cbs to a nation
	compare_game_states(ws1, ws2);

	nations::update_crisis(ws1);
	nations::update_crisis(ws2);
	compare_game_states(ws1, ws2);
	politics::update_elections(ws1);
	politics::update_elections(ws2);
	compare_game_states(ws1, ws2);

	//
	//if(ws1.current_date.value % 4 == 0) {
		ai::update_ai_colonial_investment(ws1);
		ai::update_ai_colonial_investment(ws2);
		compare_game_states(ws1, ws2);
	//}

	// Once per month updates, spread out over the month
	//switch(ymd_date.day) {
	for(int32_t index = 0; index <= 31; index++) {
		switch(index) {
		case 1:
			nations::update_monthly_points(ws1);
			nations::update_monthly_points(ws2);
			break;
		case 2:
			sys::update_modifier_effects(ws1);
			sys::update_modifier_effects(ws2);
			break;
		case 3:
			military::monthly_leaders_update(ws1);
			military::monthly_leaders_update(ws2);
			compare_game_states(ws1, ws2);
			ai::add_gw_goals(ws1);
			ai::add_gw_goals(ws2);
			break;
		case 4:
			military::reinforce_regiments(ws1);
			military::reinforce_regiments(ws2);
			compare_game_states(ws1, ws2);
			ai::make_defense(ws1);
			ai::make_defense(ws2);
			break;
		case 5:
			rebel::update_movements(ws1);
			rebel::update_movements(ws2);
			compare_game_states(ws1, ws2);
			rebel::update_factions(ws1);
			rebel::update_factions(ws2);
			break;
		case 6:
			ai::form_alliances(ws1);
			ai::form_alliances(ws2);
			compare_game_states(ws1, ws2);
			ai::make_attacks(ws1);
			ai::make_attacks(ws2);
			break;
		case 7:
			ai::update_ai_general_status(ws1);
			ai::update_ai_general_status(ws2);
			break;
		case 8:
			military::apply_attrition(ws1);
			military::apply_attrition(ws2);
			break;
		case 9:
			military::repair_ships(ws1);
			military::repair_ships(ws2);
			break;
		case 10:
			province::update_crimes(ws1);
			province::update_crimes(ws2);
			break;
		case 11:
			province::update_nationalism(ws1);
			province::update_nationalism(ws2);
			break;
		case 12:
			ai::update_ai_research(ws1);
			ai::update_ai_research(ws2);
			compare_game_states(ws1, ws2);
			rebel::update_armies(ws1);
			rebel::update_armies(ws2);
			compare_game_states(ws1, ws2);
			rebel::rebel_hunting_check(ws1);
			rebel::rebel_hunting_check(ws2);
			break;
		case 13:
			ai::perform_influence_actions(ws1);
			ai::perform_influence_actions(ws2);
			break;
		case 14:
			ai::update_focuses(ws1);
			ai::update_focuses(ws2);
			break;
		case 15:
			culture::discover_inventions(ws1);
			culture::discover_inventions(ws2);
			break;
		case 16:
			ai::take_ai_decisions(ws1);
			ai::take_ai_decisions(ws2);
			break;
		case 17:
			ai::build_ships(ws1);
			ai::build_ships(ws2);
			compare_game_states(ws1, ws2);
			ai::update_land_constructions(ws1);
			ai::update_land_constructions(ws2);
			break;
		case 18:
			ai::update_ai_econ_construction(ws1);
			ai::update_ai_econ_construction(ws2);
			break;
		case 19:
			ai::update_budget(ws1);
			ai::update_budget(ws2);
		case 20:
			nations::monthly_flashpoint_update(ws1);
			nations::monthly_flashpoint_update(ws2);
			compare_game_states(ws1, ws2);
			ai::make_defense(ws1);
			ai::make_defense(ws2);
			break;
		case 21:
			ai::update_ai_colony_starting(ws1);
			ai::update_ai_colony_starting(ws2);
			break;
		case 22:
			ai::take_reforms(ws1);
			ai::take_reforms(ws2);
			break;
		case 23:
			ai::civilize(ws1);
			ai::civilize(ws2);
			compare_game_states(ws1, ws2);
			ai::make_war_decs(ws1);
			ai::make_war_decs(ws2);
			break;
		case 24:
			rebel::execute_rebel_victories(ws1);
			rebel::execute_rebel_victories(ws2);
			compare_game_states(ws1, ws2);
			ai::make_attacks(ws1);
			ai::make_attacks(ws2);
			compare_game_states(ws1, ws2);
			rebel::update_armies(ws1);
			rebel::update_armies(ws2);
			compare_game_states(ws1, ws2);
			rebel::rebel_hunting_check(ws1);
			rebel::rebel_hunting_check(ws2);
			break;
		case 25:
			rebel::execute_province_defections(ws1);
			rebel::execute_province_defections(ws2);
			break;
		case 26:
			ai::make_peace_offers(ws1);
			ai::make_peace_offers(ws2);
			break;
		case 27:
			ai::update_crisis_leaders(ws1);
			ai::update_crisis_leaders(ws2);
			break;
		case 28:
			rebel::rebel_risings_check(ws1);
			rebel::rebel_risings_check(ws2);
			break;
		case 29:
			ai::update_war_intervention(ws1);
			ai::update_war_intervention(ws2);
			break;
		case 30:
			ai::update_ships(ws1);
			ai::update_ships(ws2);
			compare_game_states(ws1, ws2);
			rebel::update_armies(ws1);
			rebel::update_armies(ws2);
			compare_game_states(ws1, ws2);
			rebel::rebel_hunting_check(ws1);
			rebel::rebel_hunting_check(ws2);
			break;
		case 31:
			ai::update_cb_fabrication(ws1);
			ai::update_cb_fabrication(ws2);
			break;
		default:
			break;
		}
		compare_game_states(ws1, ws2);
	}

	military::apply_regiment_damage(ws1);
	military::apply_regiment_damage(ws2);
	compare_game_states(ws1, ws2);

	//if(ymd_date.day == 1) {
	//	if(ymd_date.month == 1) {
			// yearly update : redo the upper house
			for(auto n : ws1.world.in_nation) {
				politics::recalculate_upper_house(ws1, n);
			}
			for(auto n : ws2.world.in_nation) {
				politics::recalculate_upper_house(ws2, n);
			}
			compare_game_states(ws1, ws2);

			ai::update_influence_priorities(ws1);
			ai::update_influence_priorities(ws2);
			compare_game_states(ws1, ws2);
	//	}
	//	if(ymd_date.month == 6) {
			ai::update_influence_priorities(ws1);
			ai::update_influence_priorities(ws2);
			compare_game_states(ws1, ws2);
	//	}
		//if(ymd_date.month == 2) {
			ai::upgrade_colonies(ws1);
			ai::upgrade_colonies(ws2);
			compare_game_states(ws1, ws2);
		//}
	//}

	ai::general_ai_unit_tick(ws1);
	ai::general_ai_unit_tick(ws2);
	compare_game_states(ws1, ws2);

	ai::daily_cleanup(ws1);
	ai::daily_cleanup(ws2);
	compare_game_states(ws1, ws2);
}

TEST_CASE("sim_none", "[determinism]") {
	// Test that the game states are equal AFTER loading
	std::unique_ptr<sys::state> game_state_1 = load_testing_scenario_file();
	std::unique_ptr<sys::state> game_state_2 = load_testing_scenario_file();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	compare_game_states(*game_state_1, *game_state_2);
}

TEST_CASE("sim_day", "[determinism]") {
	// Test that the game states are equal after loading and performing 1 tick
	std::unique_ptr<sys::state> game_state_1 = load_testing_scenario_file();
	std::unique_ptr<sys::state> game_state_2 = load_testing_scenario_file();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	checked_single_tick(*game_state_1, *game_state_2);
}

#if defined(ALICE_RUST_DATA_SHADOW) || defined(ALICE_USE_RUST_COUNTRY_LOADER) || defined(ALICE_USE_RUST_COUNTRY_HISTORY_LOADER)
TEST_CASE("effects larger than the bytecode size field run completely", "[events][oversized-effect]") {
	auto state = std::make_unique<sys::state>();
	auto nation = state->world.create_nation();
	parsers::scenario_building_context context(*state);
	parsers::error_handler err("oversized");
	auto run = [&](std::string const& text) {
		parsers::effect_building_context e_context{ context, trigger::slot_contents::nation, trigger::slot_contents::nation, trigger::slot_contents::nation };
		parsers::token_generator gen(text.data(), text.data() + text.size());
		auto key = parsers::make_effect(gen, err, e_context);
		REQUIRE(err.accumulated_errors.empty());
		REQUIRE(bool(key));
		auto const* start = state->effect_data.data() + state->effect_data_indices[key.index() + 1];
		REQUIRE(parsers::effect_is_well_formed(start, state->effect_data.data() + state->effect_data.size()));
		state->world.nation_set_infamy(nation, 0.0f);
		effect::execute(*state, key, trigger::to_generic(nation), trigger::to_generic(nation), trigger::to_generic(nation), 0, 0);
		return state->world.nation_get_infamy(nation);
	};
	std::string body;
	for(int i = 0; i < 40000; ++i)
		body += "badboy = 1 ";
	SECTION("flat") {
		CHECK(run(body + "}") == Approx(40000.0f));
	}
	SECTION("nested") {
		CHECK(run("hidden_tooltip = { " + body + "} badboy = 1 }") == Approx(40001.0f));
	}
	SECTION("random list keeps its entry") {
		CHECK(run("random_list = { 100 = { " + body + "} } }") == Approx(40000.0f));
	}
	SECTION("else stays tied to its if") {
		// the if sits at the end of one part and the else_if at the start of the next
		std::string nested;
		for(int i = 0; i < 24000; ++i)
			nested += "if = { limit = { always = yes } badboy = 1 } else_if = { badboy = 100 } ";
		CHECK(run(nested + "}") == Approx(24000.0f));
	}
}

// GFM's, or those of another mod (separated by commas) for the same tests with ALICE_TEST_GFM_ROOT pointing to it
static std::vector<native_string> mod_replaced_paths() {
	std::vector<native_string> result;
	std::string const list = std::getenv("ALICE_TEST_MOD_REPLACES") ? std::getenv("ALICE_TEST_MOD_REPLACES") : "history,events,decisions,gfx,tutorial";
	for(size_t start = 0; start < list.size();) {
		auto const end = std::min(list.find(',', start), list.size());
		result.push_back(simple_fs::utf8_to_native(list.substr(start, end - start)));
		start = end + 1;
	}
	return result;
}

TEST_CASE("GFM loads and reports its diagnostics", "[gfm][gfm-report]") {
	auto const base_root = test_environment_path("ALICE_TEST_VIC2_ROOT");
	auto const gfm_root = test_environment_path("ALICE_TEST_GFM_ROOT");
	auto const* report = std::getenv("ALICE_GFM_REPORT");
	if(!base_root || !gfm_root || !report) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT, ALICE_TEST_GFM_ROOT and ALICE_GFM_REPORT to write a load report");
		return;
	}
	auto state = std::make_unique<sys::state>();
	simple_fs::add_root(state->common_fs, *base_root);
	for(auto const& replaced : mod_replaced_paths())
		add_replaced_mod_path(state->common_fs, *base_root, replaced.c_str());
	simple_fs::add_root(state->common_fs, *gfm_root);
	parsers::error_handler err("GFM report");
	state->load_scenario_data(err, sys::year_month_day{ 1836, 1, 1 });
	REQUIRE_FALSE(err.fatal);
	std::ofstream out(report, std::ios::binary);
	out << "ERRORS\n" << err.accumulated_errors << "WARNINGS\n" << err.accumulated_warnings << "STATS\n";
	size_t options = 0;
	size_t without_effect = 0;
	auto count = [&](auto const& list, auto name) {
		for(auto const& o : list) {
			if(!o.name && !o.effect) continue;
			++options;
			if(!o.effect) {
				++without_effect;
				out << "no-effect option " << state->to_string_view(o.name) << " in " << state->to_string_view(name) << "\n";
			}
		}
	};
	state->world.for_each_national_event([&](auto e) { count(state->world.national_event_get_options(e), state->world.national_event_get_name(e)); });
	state->world.for_each_free_national_event([&](auto e) { count(state->world.free_national_event_get_options(e), state->world.free_national_event_get_name(e)); });
	state->world.for_each_provincial_event([&](auto e) { count(state->world.provincial_event_get_options(e), state->world.provincial_event_get_name(e)); });
	state->world.for_each_free_provincial_event([&](auto e) { count(state->world.free_provincial_event_get_options(e), state->world.free_provincial_event_get_name(e)); });
	size_t events = 0;
	size_t events_without_id = 0;
	auto count_id = [&](uint32_t id) {
		++events;
		if(id == 0)
			++events_without_id;
	};
	state->world.for_each_national_event([&](auto e) { count_id(state->world.national_event_get_legacy_id(e)); });
	state->world.for_each_provincial_event([&](auto e) { count_id(state->world.provincial_event_get_legacy_id(e)); });
	state->world.for_each_free_national_event([&](auto e) { count_id(state->world.free_national_event_get_legacy_id(e)); });
	state->world.for_each_free_provincial_event([&](auto e) { count_id(state->world.free_provincial_event_get_legacy_id(e)); });
	out << "events " << events << " without script id " << events_without_id << std::endl;
	state->world.for_each_national_event([&](auto e) {
		if(state->world.national_event_get_legacy_id(e) == 80432095u)
			out << "event 80432095 " << state->to_string_view(state->world.national_event_get_name(e)) << std::endl;
	});
	size_t malformed = 0;
	for(size_t i = 1; i < state->effect_data_indices.size(); ++i) {
		if(!parsers::effect_is_well_formed(state->effect_data.data() + state->effect_data_indices[i], state->effect_data.data() + state->effect_data.size()))
			++malformed;
	}
	out << "effects " << state->effect_data_indices.size() << " malformed " << malformed << " cells " << state->effect_data.size() << std::endl;
	CHECK(malformed == size_t(0));
	CHECK(state->effect_data_indices.size() < size_t(65535));
	out << "options " << options << " without effect " << without_effect << " regiments " << state->world.regiment_size() << " armies " << state->world.army_size() << "\n";
}

TEST_CASE("GFM scenario survives the reported early-February crash window", "[gfm][determinism]") {
	auto const base_root = test_environment_path("ALICE_TEST_VIC2_ROOT");
	auto const gfm_root = test_environment_path("ALICE_TEST_GFM_ROOT");
	if(!base_root || !gfm_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT and ALICE_TEST_GFM_ROOT to enable the installed-GFM tick test");
		return;
	}

	auto load_gfm_state = [&]() {
		auto state = std::make_unique<sys::state>();
		simple_fs::add_root(state->common_fs, *base_root);
		for(auto const& replaced : mod_replaced_paths()) {
			add_replaced_mod_path(state->common_fs, *base_root, replaced.c_str());
		}
		simple_fs::add_root(state->common_fs, *gfm_root);
		parsers::error_handler err("GFM deterministic tick");
		state->load_scenario_data(err, sys::year_month_day{ 1836, 1, 1 });
		INFO(err.accumulated_errors);
		INFO(err.accumulated_warnings);
		REQUIRE_FALSE(err.fatal);
		return state;
	};

	auto game_state_1 = load_gfm_state();
	auto game_state_2 = load_gfm_state();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	int tick_days = 40;
	if(auto const* requested_days = std::getenv("ALICE_GFM_TICK_DAYS"); requested_days != nullptr && requested_days[0] != '\0') {
		char* end = nullptr;
		auto const parsed = std::strtol(requested_days, &end, 10);
		REQUIRE(end != requested_days);
		REQUIRE(*end == '\0');
		REQUIRE(parsed > 0);
		REQUIRE(parsed <= 366);
		tick_days = int(parsed);
	}
	for(int day = 0; day < tick_days; ++day) {
		checked_single_tick(*game_state_1, *game_state_2);
	}

	// In addition to checking two independently loaded states for deterministic
	// evolution, optionally compare this complete serialized world to the
	// matching native-history run. The fingerprint is in-memory only and does
	// not write a scenario cache or save.
	auto const checksum = save_checksum_hex(*game_state_1);
	if(std::getenv("ALICE_PRINT_GFM_DAY40_WORLD_CHECKSUM") != nullptr) {
		std::cout << "GFM day-" << tick_days << " world checksum: " << checksum << '\n';
	}
	if(auto const* expected = std::getenv("ALICE_EXPECT_GFM_DAY40_WORLD_CHECKSUM"); expected != nullptr && expected[0] != '\0') {
		INFO("expected GFM day-40 world checksum: " << expected);
		INFO("actual GFM day-40 world checksum: " << checksum);
		REQUIRE(checksum == expected);
	}
}
#endif

TEST_CASE("sim_week", "[determinism]") {
	// Test that the game states are equal after loading and performing 7 tick
	std::unique_ptr<sys::state> game_state_1 = load_testing_scenario_file();
	std::unique_ptr<sys::state> game_state_2 = load_testing_scenario_file();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	for(int i = 0; i < 7; i++) {
		checked_single_tick(*game_state_1, *game_state_2);
	}
}

TEST_CASE("sim_month", "[determinism]") {
	// Test that the game states are equal after loading and performing 31 tick
	std::unique_ptr<sys::state> game_state_1 = load_testing_scenario_file();
	std::unique_ptr<sys::state> game_state_2 = load_testing_scenario_file();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	for(int i = 0; i < 31; i++) {
		checked_single_tick(*game_state_1, *game_state_2);
	}
}

TEST_CASE("sim_year", "[determinism]") {
	// Test that the game states are equal after loading and performing 1 tick
	std::unique_ptr<sys::state> game_state_1 = load_testing_scenario_file();
	std::unique_ptr<sys::state> game_state_2 = load_testing_scenario_file();
	game_state_2->game_seed = game_state_1->game_seed = 808080;
	for(int i = 0; i <= 365; i++) {
		checked_single_tick(*game_state_1, *game_state_2);
	}
}

// Makes a scenario file the way the launcher does, for trying a mod without it. Run from the game folder.
TEST_CASE("make a scenario file", "[make-scenario]") {
	auto const* roots = std::getenv("ALICE_MAKE_SCENARIO_ROOTS");
	auto const* name = std::getenv("ALICE_MAKE_SCENARIO_NAME");
	if(!roots || !name) {
		SUCCEED("Set ALICE_MAKE_SCENARIO_ROOTS and ALICE_MAKE_SCENARIO_NAME");
		return;
	}
	auto state = std::make_unique<sys::state>();
	simple_fs::restore_state(state->common_fs, simple_fs::utf8_to_native(roots));
	parsers::error_handler err("");
	state->load_scenario_data(err, sys::year_month_day{ 1836, 1, 1 });
	REQUIRE_FALSE(err.fatal);
	CHECK(err.accumulated_errors == "");
	sys::write_scenario_file(*state, simple_fs::utf8_to_native(name), 0);
}
