#pragma once

// Project Alice Rust country-registry C ABI. v1 is the read-only audit;
// v2 streams parsed registry entries into a C++-owned state sink.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace parsers {
class error_handler;
struct scenario_building_context;
struct country_file_context;
struct country_history_context;
}

struct alice_country_audit_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t country_count;
    std::uint32_t error_count;
    std::uint32_t warning_count;
    std::uint64_t tags_fnv1a64;
};

static_assert(sizeof(alice_country_audit_summary_v1) == 24, "Rust audit ABI size changed");

struct alice_country_registry_summary_v2 {
    std::uint32_t abi_version;
    std::uint32_t entry_count;
    std::uint32_t country_count;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_country_registry_summary_v2) == 20, "Rust registry ABI size changed");

using alice_country_registry_visitor_v2 = std::int32_t (*) (
    void* context,
    std::uint8_t const* tag,
    std::size_t tag_length,
    std::uint8_t const* country_file,
    std::size_t country_file_length,
    std::int32_t line);

struct alice_country_definition_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t command_count;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_country_definition_summary_v1) == 16, "Rust country definition ABI size changed");

// Read-only country-history comparison ABI. This does not mutate scenario
// state and exists so a native-vs-Rust differential can be established before
// any country-history loader gate is introduced.
struct alice_country_history_audit_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t applied_date_blocks;
    std::uint32_t skipped_future_blocks;
    std::uint32_t unsupported_fields;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_country_history_audit_summary_v1) == 24, "Rust country history audit ABI size changed");

struct alice_country_history_visit_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t event_count;
    std::uint32_t applied_date_blocks;
    std::uint32_t skipped_future_blocks;
    std::uint32_t unsupported_fields;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_country_history_visit_summary_v1) == 28, "Rust country history visitor ABI size changed");

struct alice_province_history_visit_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t event_count;
    std::uint32_t applied_date_blocks;
    std::uint32_t skipped_future_blocks;
    std::uint32_t unsupported_fields;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_province_history_visit_summary_v1) == 28, "Rust province history visitor ABI size changed");

struct alice_pop_history_visit_summary_v1 {
    std::uint32_t abi_version;
    std::uint32_t event_count;
    std::uint32_t error_count;
    std::uint32_t warning_count;
};

static_assert(sizeof(alice_pop_history_visit_summary_v1) == 16, "Rust pop history visitor ABI size changed");
using alice_oob_file_visit_summary_v1 = alice_pop_history_visit_summary_v1;

using alice_country_history_visitor_v1 = std::int32_t (*) (
    void* context,
    std::uint8_t const* source,
    std::size_t source_length,
    std::int32_t line,
    std::uint8_t in_dated_block);

using alice_pop_history_visitor_v1 = std::int32_t (*) (
    void* context,
    std::uint8_t const* source,
    std::size_t source_length,
    std::int32_t line);
using alice_oob_file_visitor_v1 = alice_pop_history_visitor_v1;

using alice_country_definition_visitor_v1 = std::int32_t (*) (
    void* context,
    std::uint32_t kind,
    std::uint8_t const* key,
    std::size_t key_length,
    std::uint8_t const* value,
    std::size_t value_length,
    std::uint32_t colour,
    std::int32_t line);

extern "C" std::int32_t alice_country_audit_v1(
    std::uint8_t const* input,
    std::size_t input_len,
    alice_country_audit_summary_v1* output);

extern "C" std::int32_t alice_country_registry_visit_v2(
    std::uint8_t const* input,
    std::size_t input_length,
    alice_country_registry_visitor_v2 visitor,
    void* context,
    alice_country_registry_summary_v2* output);

extern "C" std::int32_t alice_country_definition_visit_v1(
    std::uint8_t const* input,
    std::size_t input_length,
    alice_country_definition_visitor_v1 visitor,
    void* context,
    alice_country_definition_summary_v1* output);

extern "C" std::int32_t alice_country_history_audit_v1(
    std::uint8_t const* input,
    std::size_t input_length,
    std::uint16_t year,
    std::uint8_t month,
    std::uint8_t day,
    alice_country_history_audit_summary_v1* output);

extern "C" std::int32_t alice_country_history_visit_v1(
    std::uint8_t const* input,
    std::size_t input_length,
    std::uint16_t year,
    std::uint8_t month,
    std::uint8_t day,
    alice_country_history_visitor_v1 visitor,
    void* context,
    alice_country_history_visit_summary_v1* output);

extern "C" std::int32_t alice_province_history_visit_v1(
    std::uint8_t const* input,
    std::size_t input_length,
    std::uint16_t year,
    std::uint8_t month,
    std::uint8_t day,
    alice_country_history_visitor_v1 visitor,
    void* context,
    alice_province_history_visit_summary_v1* output);

extern "C" std::int32_t alice_pop_history_visit_v1(
    std::uint8_t const* input,
    std::size_t input_length,
    alice_pop_history_visitor_v1 visitor,
    void* context,
    alice_pop_history_visit_summary_v1* output);
extern "C" std::int32_t alice_oob_file_visit_v1(
    std::uint8_t const* input, std::size_t input_length,
    alice_oob_file_visitor_v1 visitor, void* context,
    alice_oob_file_visit_summary_v1* output);

namespace rust_data_shadow {
    // Compare unique tag counts and ordered tag fingerprints. Never change
    // scenario state, even on disagreement or a Rust parse diagnostic.
    void audit_country_file(char const* input, std::size_t input_len, std::vector<std::uint32_t> native_tags);

    // Rust is authoritative for parsing source-order scalar country registry
    // entries. C++ owns the game state and applies every entry through the
    // established national_identity_file sink. Returns false without falling
    // back to native parsing when the ABI boundary itself fails.
    bool load_country_registry(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::scenario_building_context& context);

    // Rust owns the outer `common/countries/*.txt` grammar and source order.
    // The existing native sinks still apply state and compile party triggers,
    // which keeps the migration selectable without duplicating C++ world data.
    bool load_country_definition(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::country_file_context& context);

    // Rust chooses active date blocks and statement ordering for a history
    // file.  C++ retains sole ownership of scenario state and applies each
    // original statement through the established country-history parser.
    bool load_country_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::country_history_context& context);

    // Rust owns active-date traversal for text province history files. CSV
    // extensions remain on their native path; C++ applies every selected raw
    // statement through the established province-history parser.
    bool load_province_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::province_file_context& context);

    // Rust owns source-ordered parsing of one text population-history file;
    // C++ retains directory date selection and all population state mutation.
    bool load_pop_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::scenario_building_context& context);
    bool load_oob_file(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::oob_file_context& context);
}
