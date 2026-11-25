#include "catch.hpp"
#include "system_state.hpp"
#include "serialization.hpp"
#include "game_module.hpp"

// A made-up scenario: a grid of square provinces shared out between countries. It uses no game's data.
namespace module_tests {

struct grid {
	int32_t columns = 0;
	int32_t rows = 0;
	int32_t cell = 0;
	int32_t countries = 0;
	int32_t months_seen = 0;
};

static bool load(sys::state& state, void* context) {
	auto const& g = *static_cast<grid*>(context);
	auto& map = state.map_state.map_data;
	map.size_x = uint32_t(g.columns * g.cell);
	map.size_y = uint32_t(g.rows * g.cell);
	map.province_id_map.assign(size_t(map.size_x) * map.size_y, uint16_t(0));
	std::vector<dcon::nation_id> owners;
	for(int32_t i = 0; i < g.countries; ++i) {
		auto const nation = state.world.create_nation();
		// Explicit initialized points keep this fixture outside the legacy save migration.
		state.world.nation_set_diplomatic_points(nation, 3.0f);
		owners.push_back(nation);
	}
	for(int32_t i = 0; i < g.columns * g.rows; ++i) {
		auto const p = state.world.create_province();
		state.world.force_create_province_ownership(p, owners[size_t(i % g.countries)]);
		for(int32_t y = 0; y < g.cell; ++y)
			for(int32_t x = 0; x < g.cell; ++x)
				map.province_id_map[size_t((i / g.columns) * g.cell + y) * map.size_x + size_t((i % g.columns) * g.cell + x)] = province::to_map_id(p);
	}
	return true;
}
// once a month, the first province changes hands
static void monthly(sys::state& state, void* context) {
	if(!extension::is_due(extension::schedule::monthly, state.current_date.to_ymd(state.start_date)))
		return;
	auto& g = *static_cast<grid*>(context);
	++g.months_seen;
	auto const n = dcon::nation_id(dcon::nation_id::value_base_t(g.months_seen % g.countries));
	state.world.force_create_province_ownership(dcon::province_id(0), n);
}
static bool add_hooks(sys::state& state, void* context) {
	return state.tick_hooks.add(extension::tick_phase::after_update, monthly, context);
}
static extension::game_module module_for(grid& g) {
	return extension::game_module{ "synthetic-grid", { 1200, 1, 1 }, { 1300, 1, 1 }, load, add_hooks, &g };
}
static std::vector<uint8_t> save(sys::state& state) {
	std::vector<uint8_t> buffer(sys::sizeof_save_section(state));
	auto const end = sys::write_save_section(buffer.data(), state);
	REQUIRE(size_t(end - buffer.data()) == buffer.size());
	return buffer;
}

} // namespace module_tests

TEST_CASE("module_map_and_province_count", "[module]") {
	for(auto g : { module_tests::grid{ 3, 2, 4, 2 }, module_tests::grid{ 40, 25, 2, 7 }, module_tests::grid{ 160, 100, 1, 50 } }) {
		auto state = std::make_unique<sys::state>();
		REQUIRE(extension::start_module(*state, module_tests::module_for(g)));
		REQUIRE(int32_t(state->world.province_size()) == g.columns * g.rows);
		REQUIRE(int32_t(state->world.nation_size()) == g.countries);
		REQUIRE(int32_t(state->map_state.map_data.size_x) == g.columns * g.cell);
	}
}

TEST_CASE("module_selection_and_ownership", "[module]") {
	module_tests::grid g{ 5, 4, 3, 3 };
	auto state = std::make_unique<sys::state>();
	REQUIRE(extension::start_module(*state, module_tests::module_for(g)));
	auto const& map = state->map_state.map_data;
	for(int32_t i = 0; i < 20; ++i) { // the pixel in the middle of every province
		auto const p = province::from_map_id(map.province_id_map[size_t((i / 5) * 3 + 1) * map.size_x + size_t((i % 5) * 3 + 1)]);
		state->map_state.set_selected_province(p);
		REQUIRE(state->map_state.get_selected_province().index() == i);
		REQUIRE(state->world.province_get_nation_from_province_ownership(p).index() == i % 3);
	}
}

TEST_CASE("module_time_and_schedule", "[module]") {
	module_tests::grid g{ 2, 2, 1, 2 };
	auto state = std::make_unique<sys::state>();
	REQUIRE(extension::start_module(*state, module_tests::module_for(g)));
	for(int32_t i = 0; i < 366; ++i) // 1200 is a leap year
		REQUIRE(extension::advance_module_day(*state));
	auto const day = state->current_date.to_ymd(state->start_date);
	REQUIRE(day.year == 1201);
	REQUIRE(int(day.month) == 1);
	REQUIRE(int(day.day) == 1);
	REQUIRE(g.months_seen == 12);
	int32_t rest = 0;
	while(extension::advance_module_day(*state))
		++rest;
	REQUIRE(366 + rest == sys::days_difference({ 1200, 1, 1 }, { 1300, 1, 1 }) - 1);
}

TEST_CASE("module_refuses_invalid_definitions", "[module]") {
	module_tests::grid g{ 2, 2, 1, 2 };
	auto state = std::make_unique<sys::state>();
	auto m = module_tests::module_for(g);
	m.end = { 1400, 1, 1 }; // more than 16 bits of days
	REQUIRE_FALSE(extension::start_module(*state, m));
	m.end = m.start;
	REQUIRE_FALSE(extension::start_module(*state, m));
	m = module_tests::module_for(g);
	m.load = nullptr;
	REQUIRE_FALSE(extension::start_module(*state, m));
	REQUIRE(int32_t(state->world.province_size()) == 0);
}

TEST_CASE("module_save_and_load", "[module]") {
	module_tests::grid g{ 6, 6, 2, 4 };
	auto a = std::make_unique<sys::state>();
	REQUIRE(extension::start_module(*a, module_tests::module_for(g)));
	for(int32_t i = 0; i < 100; ++i)
		REQUIRE(extension::advance_module_day(*a));
	auto const saved = module_tests::save(*a);

	module_tests::grid g2{ 6, 6, 2, 4 };
	auto b = std::make_unique<sys::state>();
	REQUIRE(extension::start_module(*b, module_tests::module_for(g2)));
	REQUIRE_FALSE(b->current_date == a->current_date);
	sys::read_save_section(saved.data(), saved.data() + saved.size(), *b);
	REQUIRE(b->current_date == a->current_date);
	for(int32_t i = 0; i < 36; ++i) {
		dcon::province_id const p{ dcon::province_id::value_base_t(i) };
		REQUIRE(a->world.province_get_nation_from_province_ownership(p) == b->world.province_get_nation_from_province_ownership(p));
	}
	REQUIRE(a->get_save_checksum().is_equal(b->get_save_checksum()));
}

TEST_CASE("module_benchmark", "[.benchmark]") {
	module_tests::grid g{ 160, 100, 1, 50 };
	auto state = std::make_unique<sys::state>();
	REQUIRE(extension::start_module(*state, module_tests::module_for(g)));
	BENCHMARK("advance one day, 16000 provinces") {
		if(!extension::advance_module_day(*state))
			state->current_date = sys::date(sys::year_month_day{ 1200, 1, 1 }, state->start_date);
		return state->current_date.value;
	};
	BENCHMARK("save checksum, 16000 provinces") {
		return state->get_save_checksum();
	};
}
