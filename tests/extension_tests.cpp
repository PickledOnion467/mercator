#include "catch.hpp"
#include "engine_identity.hpp"
#include "indexed_bitmap.hpp"
#include "network.hpp"
#include "system_state.hpp"
#include "tick_hooks.hpp"

namespace extension_tests {

// 8 bit picture with a four color table; pixels are in file order (bottom row first)
static std::vector<uint8_t> bitmap(int32_t x, int32_t y, uint32_t compression, std::vector<uint8_t> const& pixels) {
	std::vector<uint8_t> f(14 + 40 + 16, uint8_t(0));
	auto const put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(f.data() + at, &v, n); };
	put(10, uint32_t(f.size()), 4);
	put(14, 40, 4);
	put(18, uint32_t(x), 4);
	put(22, uint32_t(y), 4);
	put(28, 8, 2);
	put(30, compression, 4);
	put(46, 4, 4);
	f[54 + 4 + 2] = 30; // red of color 1
	f.insert(f.end(), pixels.begin(), pixels.end());
	return f;
}

static std::vector<int> calls;
static void record(sys::state&, void* context) {
	calls.push_back(*static_cast<int*>(context));
}
static void change_seed(sys::state& state, void*) {
	state.game_seed += 1;
}

} // namespace extension_tests

TEST_CASE("bitmap_without_padding", "[extension]") { // the former loader never finished here
	std::vector<map::bmp_pixel_data> colors;
	auto const f = extension_tests::bitmap(4, 2, 0, { 0, 1, 2, 3, 3, 2, 1, 0 });
	auto const r = map::decode_indexed_bitmap(f.data(), f.size(), 4, 2, 255, &colors);
	REQUIRE(r.has_value());
	REQUIRE((*r == std::vector<uint8_t>{ 3, 2, 1, 0, 0, 1, 2, 3 }));
	REQUIRE(colors.size() == size_t(4));
	REQUIRE(int(colors[1].red) == 30);
}

TEST_CASE("bitmap_with_padding", "[extension]") {
	auto const f = extension_tests::bitmap(4, 1, 0, { 1, 2, 3, 0 });
	auto const r = map::decode_indexed_bitmap(f.data(), f.size(), 4, 6, 255, nullptr); // five free rows: three above
	REQUIRE(r.has_value());
	for(int i = 0; i < 24; ++i)
		REQUIRE(int((*r)[size_t(i)]) == (i >= 12 && i < 16 ? (i - 12 + 1) % 4 : 255));
}

TEST_CASE("bitmap_rle", "[extension]") {
	auto const f = extension_tests::bitmap(4, 2, 1, { 4, 1, 0, 0, 0, 3, 2, 3, 2, 0, 1, 0, 0, 1 });
	auto const r = map::decode_indexed_bitmap(f.data(), f.size(), 4, 2, 255, nullptr);
	REQUIRE(r.has_value());
	REQUIRE((*r == std::vector<uint8_t>{ 2, 3, 2, 0, 1, 1, 1, 1 }));
}

TEST_CASE("bitmap_damaged_files", "[extension]") {
	auto f = extension_tests::bitmap(4, 2, 0, { 1, 1, 1, 1, 2, 2, 2, 2 });
	for(size_t n = 0; n <= f.size(); ++n) // every possible early end
		REQUIRE(map::decode_indexed_bitmap(f.data(), n, 4, 2, 255, nullptr).has_value() == (n >= 54));
	auto const rle = extension_tests::bitmap(4, 2, 1, { 2, 1, 0, 2, 255, 255, 255, 2, 0, 200, 1 });
	for(size_t n = 54; n <= rle.size(); ++n)
		REQUIRE(map::decode_indexed_bitmap(rle.data(), n, 4, 2, 255, nullptr).has_value());
	f[14] = 99;
	REQUIRE_FALSE(map::decode_indexed_bitmap(f.data(), f.size(), 4, 2, 255, nullptr).has_value());
}

TEST_CASE("tick_hooks_order_and_limit", "[extension]") {
	extension::tick_hooks hooks;
	auto game_state = std::make_unique<sys::state>();
	auto const phase = extension::tick_phase::after_update;
	extension_tests::calls.clear();
	int a = 1;
	int b = 2;
	REQUIRE_FALSE(hooks.add(phase, nullptr));
	REQUIRE(hooks.add(phase, extension_tests::record, &b));
	REQUIRE(hooks.add(phase, extension_tests::record, &a));
	hooks.run(extension::tick_phase::before_update, *game_state);
	REQUIRE(extension_tests::calls.empty());
	hooks.run(phase, *game_state);
	REQUIRE((extension_tests::calls == std::vector<int>{ 2, 1 }));
	while(hooks.size(phase) < extension::tick_hooks::capacity)
		REQUIRE(hooks.add(phase, extension_tests::record, &a));
	REQUIRE_FALSE(hooks.add(phase, extension_tests::record, &a));
}

TEST_CASE("state_owns_tick_hooks", "[extension]") {
	auto game_state = std::make_unique<sys::state>();
	auto const phase = extension::tick_phase::before_update;
	REQUIRE(game_state->tick_hooks.size(phase) == size_t(0));
	REQUIRE(game_state->tick_hooks.add(phase, extension_tests::change_seed));
	auto const seed = game_state->game_seed;
	game_state->tick_hooks.run(phase, *game_state);
	REQUIRE(game_state->game_seed == seed + 1);
}

TEST_CASE("identity_differs_from_victoria_build", "[extension]") {
	REQUIRE(network::default_server_port == engine::default_port);
	REQUIRE(network::default_server_port != 1984);
	REQUIRE(std::string(ENGINE_DATA_FOLDER) != "Project Alice");
	REQUIRE(std::string(ENGINE_DATA_VARIABLE) != "ALICE_DATA_DIR");
}
