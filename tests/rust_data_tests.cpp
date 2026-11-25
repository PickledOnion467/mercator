#if defined(ALICE_RUST_DATA_SHADOW) || defined(ALICE_USE_RUST_COUNTRY_LOADER) || defined(ALICE_USE_RUST_COUNTRY_HISTORY_LOADER) || defined(ALICE_USE_RUST_PROVINCE_HISTORY_LOADER) || defined(ALICE_USE_RUST_POP_HISTORY_LOADER) || defined(ALICE_USE_RUST_OOB_LOADER)

#include "rust_data_shadow.hpp"

#include <cstdlib>
#include <iostream>

namespace {

struct country_registry_snapshot {
	std::vector<std::pair<std::uint32_t, std::string>> tag_to_file;
	std::uint32_t identity_count = 0;
	std::string errors;
	std::string warnings;
};

country_registry_snapshot snapshot_country_registry(parsers::scenario_building_context const& context, parsers::error_handler const& err) {
	country_registry_snapshot result;
	result.identity_count = context.state.world.national_identity_size();
	result.errors = err.accumulated_errors;
	result.warnings = err.accumulated_warnings;
	result.tag_to_file.reserve(context.map_of_ident_names.size());
	for(auto const& entry : context.map_of_ident_names) {
		result.tag_to_file.emplace_back(entry.first, context.file_names_for_idents[entry.second]);
	}
	std::sort(result.tag_to_file.begin(), result.tag_to_file.end());
	return result;
}

country_registry_snapshot parse_native_country_registry(std::string_view source) {
	auto state = std::make_unique<sys::state>();
	parsers::scenario_building_context context(*state);
	parsers::error_handler err("countries.txt");
	parsers::token_generator gen(source.data(), source.data() + source.size());
	parsers::parse_national_identity_file(gen, err, context);
	return snapshot_country_registry(context, err);
}

std::pair<bool, country_registry_snapshot> parse_rust_country_registry(std::string_view source) {
	auto state = std::make_unique<sys::state>();
	parsers::scenario_building_context context(*state);
	parsers::error_handler err("countries.txt");
	auto const loaded = rust_data_shadow::load_country_registry(source.data(), source.size(), err, context);
	return {loaded, snapshot_country_registry(context, err)};
}

void require_same_snapshot(country_registry_snapshot const& native, country_registry_snapshot const& rust) {
	REQUIRE(rust.identity_count == native.identity_count);
	REQUIRE(rust.errors == native.errors);
	REQUIRE(rust.warnings == native.warnings);
	REQUIRE(rust.tag_to_file.size() == native.tag_to_file.size());
	for(size_t i = 0; i < native.tag_to_file.size(); ++i) {
		REQUIRE(rust.tag_to_file[i].first == native.tag_to_file[i].first);
		REQUIRE(rust.tag_to_file[i].second == native.tag_to_file[i].second);
	}
}

struct country_history_snapshot {
	float prestige = 0.0f;
	int16_t colonial_points = 0;
	bool civilized = false;
	bool not_releasable = false;
	std::string errors;
	std::string warnings;
};

template<typename Parse>
country_history_snapshot parse_country_history(std::string_view source, Parse&& parse) {
	auto state = std::make_unique<sys::state>();
	state->start_date = sys::absolute_time_point(sys::year_month_day{1836, 1, 1});
	state->current_date = sys::date(sys::year_month_day{1836, 1, 2}, state->start_date);
	parsers::scenario_building_context outer(*state);
	auto identity = state->world.create_national_identity();
	auto nation = state->world.create_nation();
	state->world.try_create_identity_holder(nation, identity);
	std::vector<std::pair<dcon::nation_id, dcon::decision_id>> pending_decisions;
	parsers::country_history_context context{outer, identity, nation, pending_decisions};
	parsers::error_handler err("ENG - England.txt");
	bool const loaded = parse(source, err, context);
	REQUIRE(loaded);
	return country_history_snapshot{
		state->world.nation_get_prestige(nation),
		state->world.nation_get_permanent_colonial_points(nation),
		state->world.nation_get_is_civilized(nation),
		state->world.national_identity_get_is_not_releasable(identity),
		err.accumulated_errors,
		err.accumulated_warnings,
	};
}

country_history_snapshot parse_native_country_history(std::string_view source) {
	return parse_country_history(source, [](std::string_view input, parsers::error_handler& err,
			parsers::country_history_context& context) {
		parsers::token_generator gen(input.data(), input.data() + input.size());
		parsers::parse_country_history_file(gen, err, context);
		return true;
	});
}

country_history_snapshot parse_rust_country_history(std::string_view source) {
	return parse_country_history(source, [](std::string_view input, parsers::error_handler& err,
			parsers::country_history_context& context) {
		return rust_data_shadow::load_country_history(input.data(), input.size(), err, context);
	});
}

void require_same_history_snapshot(country_history_snapshot const& native, country_history_snapshot const& rust) {
	REQUIRE(rust.prestige == native.prestige);
	REQUIRE(rust.colonial_points == native.colonial_points);
	REQUIRE(rust.civilized == native.civilized);
	REQUIRE(rust.not_releasable == native.not_releasable);
	REQUIRE(rust.errors == native.errors);
	REQUIRE(rust.warnings == native.warnings);
}

struct province_history_snapshot {
	uint8_t life_rating = 0;
	bool colonial = false;
	bool slave = false;
	std::string errors;
	std::string warnings;
};

template<typename Parse>
province_history_snapshot parse_province_history(std::string_view source, Parse&& parse) {
	auto state = std::make_unique<sys::state>();
	state->start_date = sys::absolute_time_point(sys::year_month_day{1836, 1, 1});
	state->current_date = sys::date(sys::year_month_day{1836, 1, 2}, state->start_date);
	parsers::scenario_building_context outer(*state);
	auto province = state->world.create_province();
	parsers::province_file_context context{outer, province};
	parsers::error_handler err("1 - Test Province.txt");
	bool const loaded = parse(source, err, context);
	REQUIRE(loaded);
	return province_history_snapshot{
		state->world.province_get_life_rating(province),
		state->world.province_get_is_colonial(province),
		state->world.province_get_is_slave(province),
		err.accumulated_errors,
		err.accumulated_warnings,
	};
}

province_history_snapshot parse_native_province_history(std::string_view source) {
	return parse_province_history(source, [](std::string_view input, parsers::error_handler& err,
			parsers::province_file_context& context) {
		parsers::token_generator gen(input.data(), input.data() + input.size());
		parsers::parse_province_history_file(gen, err, context);
		return true;
	});
}

province_history_snapshot parse_rust_province_history(std::string_view source) {
	return parse_province_history(source, [](std::string_view input, parsers::error_handler& err,
			parsers::province_file_context& context) {
		return rust_data_shadow::load_province_history(input.data(), input.size(), err, context);
	});
}

void require_same_province_history_snapshot(province_history_snapshot const& native, province_history_snapshot const& rust) {
	REQUIRE(rust.life_rating == native.life_rating);
	REQUIRE(rust.colonial == native.colonial);
	REQUIRE(rust.slave == native.slave);
	REQUIRE(rust.errors == native.errors);
	REQUIRE(rust.warnings == native.warnings);
}

std::optional<native_string> test_environment_path(char const* name) {
	if(auto const* value = std::getenv(name); value != nullptr && value[0] != '\0') {
		return simple_fs::utf8_to_native(value);
	}
	return std::nullopt;
}

std::string save_checksum_hex(sys::state& state) {
	// get_save_checksum serializes the entire world save record and hashes it
	// with BLAKE2b. It is intentionally used here instead of a hand-picked
	// country subset so a native-history run can serve as a whole-world oracle
	// for the Rust-history build without writing a save file.
	auto const key = state.get_save_checksum();
	static constexpr char hex[] = "0123456789abcdef";
	std::string result;
	result.reserve(sys::checksum_key::key_size * 2);
	for(auto const byte : key.key) {
		result.push_back(hex[byte >> 4]);
		result.push_back(hex[byte & 0x0f]);
	}
	return result;
}

void add_replaced_mod_path(simple_fs::file_system& file_system, native_string const& base_root, native_string_view relative_path) {
	auto replaced_path = base_root;
	if(!replaced_path.empty() && replaced_path.back() != NATIVE_DIR_SEPARATOR) {
		replaced_path += NATIVE_DIR_SEPARATOR;
	}
	replaced_path += relative_path;
	if(replaced_path.back() != NATIVE_DIR_SEPARATOR) {
		replaced_path += NATIVE_DIR_SEPARATOR;
	}
	simple_fs::add_ignore_path(file_system, replaced_path);
}

void configure_gfm_file_system(simple_fs::file_system& file_system, native_string const& base_root, native_string const& gfm_root) {
	simple_fs::add_root(file_system, base_root);
	for(auto const* replaced : { NATIVE("history"), NATIVE("events"), NATIVE("decisions"), NATIVE("gfx"), NATIVE("tutorial") }) {
		add_replaced_mod_path(file_system, base_root, replaced);
	}
	simple_fs::add_root(file_system, gfm_root);
}

} // namespace

TEST_CASE("Rust country registry applies the native country sink equivalently", "[rust_data]") {
	// This fixture deliberately exercises source order, exact tag case,
	// duplicate replacement, native warning handling, and native rejection of
	// reserved/invalid tags. Rust owns registry parsing; the existing native
	// sink remains the sole owner of world mutation and diagnostics.
	char const source[] =
		"ENG = \"countries/England.txt\"\n"
		"fra = \"countries/France.txt\"\n"
		"ENG = \"countries/England Revised.txt\"\n"
		"WHO = \"countries/Warning.txt\"\n"
		"NOT = \"countries/Rejected.txt\"\n"
		"ZZ = \"countries/TooShort.txt\"\n";

	auto const native = parse_native_country_registry(source);
	auto const [loaded, rust] = parse_rust_country_registry(source);

	REQUIRE(loaded);
	require_same_snapshot(native, rust);
}

#if defined(ALICE_USE_RUST_COUNTRY_HISTORY_LOADER)
TEST_CASE("Rust country history applies native state callbacks equivalently", "[rust_data]") {
	char const source[] =
		"prestige = 1\n"
		"colonial_points = 3\n"
		"civilized = no\n"
		"is_releasable_vassal = yes\n"
		"1836.1.2 = { prestige = 4 colonial_points = 7 civilized = yes is_releasable_vassal = no }\n"
		"1837.1.1 = { prestige = 99 colonial_points = 99 civilized = no }\n";

	auto const native = parse_native_country_history(source);
	auto const rust = parse_rust_country_history(source);
	require_same_history_snapshot(native, rust);
}
#endif

#if defined(ALICE_USE_RUST_PROVINCE_HISTORY_LOADER)
TEST_CASE("Rust province history applies native state callbacks equivalently", "[rust_data]") {
	char const source[] =
		"life_rating = 30\n"
		"colony = 1\n"
		"is_slave = no\n"
		"1836.1.2 = { life_rating = 42 colony = 0 is_slave = yes }\n"
		"1837.1.1 = { life_rating = 99 }\n";

	auto const native = parse_native_province_history(source);
	auto const rust = parse_rust_province_history(source);
	require_same_province_history_snapshot(native, rust);
}
#endif

TEST_CASE("Country loaders initialize the installed GFM scenario without mutating it", "[rust_data][gfm]") {
	auto const base_root = test_environment_path("ALICE_TEST_VIC2_ROOT");
	auto const gfm_root = test_environment_path("ALICE_TEST_GFM_ROOT");
	if(!base_root || !gfm_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT and ALICE_TEST_GFM_ROOT to enable the installed-GFM integration test");
		return;
	}

	// Mirror parsers::mod_file::add_to_file_system for GFM.mod. This deliberately
	// calls load_scenario_data directly, so it cannot create a scenario cache,
	// save, or alter the installed mod.
	auto state = std::make_unique<sys::state>();
	configure_gfm_file_system(state->common_fs, *base_root, *gfm_root);

	parsers::error_handler err("GFM integration test");
	state->load_scenario_data(err, sys::year_month_day{ 1836, 1, 1 });
	INFO(err.accumulated_errors);
	INFO(err.accumulated_warnings);
	REQUIRE_FALSE(err.fatal);

	// Set ALICE_EXPECT_GFM_WORLD_CHECKSUM to a fingerprint emitted by a
	// separately configured native-history build to make this a full world-state
	// differential. The print switch is deliberately opt-in, keeping ordinary
	// test runs quiet and read-only.
	auto const checksum = save_checksum_hex(*state);
	if(std::getenv("ALICE_PRINT_GFM_WORLD_CHECKSUM") != nullptr) {
		std::cout << "GFM world checksum: " << checksum << '\n';
	}
	if(auto const* expected = std::getenv("ALICE_EXPECT_GFM_WORLD_CHECKSUM"); expected != nullptr && expected[0] != '\0') {
		INFO("expected GFM world checksum: " << expected);
		INFO("actual GFM world checksum: " << checksum);
		REQUIRE(checksum == expected);
	}
}

TEST_CASE("Country loaders initialize the installed vanilla scenario without mutating it", "[rust_data][vanilla]") {
	auto const base_root = test_environment_path("ALICE_TEST_VIC2_ROOT");
	if(!base_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the installed-vanilla integration test");
		return;
	}

	// Do not use load_testing_scenario_file here: that legacy helper may create
	// tests_scenario.bin. Direct loading exercises the installed data while
	// keeping this integration/parity test entirely in memory.
	auto state = std::make_unique<sys::state>();
	simple_fs::add_root(state->common_fs, *base_root);

	parsers::error_handler err("vanilla integration test");
	state->load_scenario_data(err, sys::year_month_day{ 1836, 1, 1 });
	INFO(err.accumulated_errors);
	INFO(err.accumulated_warnings);
	REQUIRE_FALSE(err.fatal);

	auto const checksum = save_checksum_hex(*state);
	if(std::getenv("ALICE_PRINT_VANILLA_WORLD_CHECKSUM") != nullptr) {
		std::cout << "Vanilla world checksum: " << checksum << '\n';
	}
	if(auto const* expected = std::getenv("ALICE_EXPECT_VANILLA_WORLD_CHECKSUM"); expected != nullptr && expected[0] != '\0') {
		INFO("expected vanilla world checksum: " << expected);
		INFO("actual vanilla world checksum: " << checksum);
		REQUIRE(checksum == expected);
	}
}

#endif
