#include "catch.hpp"
#include "text.hpp"

TEST_CASE("text from csv", "[parsers]") {
	SECTION("sample_lines") {

		std::unique_ptr<sys::state> state = std::make_unique<sys::state>();

		constexpr char input[] = "LABEL;ignored;Text$d$more";
		text::consume_csv_file(*state, input, sizeof(input) - 1, 2, false);

		auto key = state->lookup_key("label");
		REQUIRE(bool(key) == true);
		auto const found = state->locale_key_to_text_sequence.find(key);
		REQUIRE(found != state->locale_key_to_text_sequence.end());
		REQUIRE(state->locale_string_view(found->second) == "Text$d$more");
	}
	SECTION("multiple_lines") {
		std::unique_ptr<sys::state> state = std::make_unique<sys::state>();

		constexpr char input[] = "LABEL;ignored;Text$d$more\r\nBBB;ignored;extra\nCCC;ignored;last";
		text::consume_csv_file(*state, input, sizeof(input) - 1, 2, false);

		REQUIRE(state->locale_key_to_text_sequence.size() == size_t(3));

		{
			auto key = state->lookup_key("label");
			REQUIRE(bool(key) == true);
			auto const found = state->locale_key_to_text_sequence.find(key);
			REQUIRE(found != state->locale_key_to_text_sequence.end());
			REQUIRE(state->locale_string_view(found->second) == "Text$d$more");
		}
		{
			auto key = state->lookup_key("ccc");
			REQUIRE(bool(key) == true);
			auto const found = state->locale_key_to_text_sequence.find(key);
			REQUIRE(found != state->locale_key_to_text_sequence.end());
			REQUIRE(state->locale_string_view(found->second) == "last");
		}
	}
}

#ifndef IGNORE_REAL_FILES_TESTS
TEST_CASE("text game files parsing", "[parsers]") {
	SECTION("empty_file_with_types") {
		std::unique_ptr<sys::state> state = std::make_unique<sys::state>();

		add_root(state->common_fs, NATIVE("."));

		parsers::error_handler err("");
		text::load_text_data(*state, 2, err);

		{
			REQUIRE(state->text_components.size() > size_t(100));
			REQUIRE(state->text_sequences.size() > size_t(100));

			auto it = state->key_to_text_sequence.find(std::string_view("player_lost_desc"));
			REQUIRE(it != state->key_to_text_sequence.end());
			auto key = it->second;
			REQUIRE(bool(key) == true);
			REQUIRE(state->text_sequences[key].component_count == 3);
			REQUIRE(state->to_string_view(
			            state->text_components[state->text_sequences[key].starting_component + 2].data.text_key) == " disconnected. Choose your action.");
		}
	}
}
#endif
