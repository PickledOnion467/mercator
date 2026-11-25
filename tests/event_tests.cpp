#include "catch2/catch.hpp"

#include "events.hpp"
#include "system_state.hpp"

TEST_CASE("Event choices reject invalid indexes and consume a pending event once", "[events]") {
	auto state = std::make_unique<sys::state>();
	auto event_id = state->world.create_national_event();
	auto pending = event::pending_human_n_event{
		9u, 17u, 0, 0, sys::date{1}, event_id, dcon::nation_id{}, event::slot_type::none, event::slot_type::none
	};
	state->pending_n_event.push_back(pending);

	// The first value outside the fixed option array must not index it or close
	// the event. This specifically guards the former `>` versus `>=` bug.
	event::take_option(*state, pending, uint8_t(sys::max_event_options));
	REQUIRE(state->pending_n_event.size() == size_t{1});

	// A valid option executes its compiled scripted effect while consuming the
	// matching pending event. Replaying the same command cannot find it, which
	// proves the once-only guard applies to the effect as well as the popup.
	state->military_definitions.world_wars_enabled = false;
	state->world.national_event_get_options(event_id)[0].name = dcon::text_key{1};
	state->world.national_event_get_options(event_id)[0].effect = state->commit_effect_data({
		uint16_t(effect::world_wars_enabled_yes | effect::no_payload)
	});
	event::take_option(*state, pending, 0);
	REQUIRE(state->pending_n_event.empty());
	REQUIRE(state->military_definitions.world_wars_enabled);

	state->military_definitions.world_wars_enabled = false;
	event::take_option(*state, pending, 0);
	REQUIRE(state->pending_n_event.empty());
	REQUIRE_FALSE(state->military_definitions.world_wars_enabled);
}
