#include "rust_data_shadow.hpp"

#include "simple_fs.hpp"
#include "dcon_generated.hpp"
#include "parsers_declarations.hpp"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace rust_data_shadow {
namespace {
constexpr std::uint64_t fnv_offset = 14695981039346656037ULL;
constexpr std::uint64_t fnv_prime = 1099511628211ULL;

void log_report(std::string const& report) {
    std::clog << report;
#ifdef _WIN32
    // Alice uses the GUI subsystem on Windows; there may be no console.
    // Visual Studio's Output window / DebugView can receive this message.
    OutputDebugStringA(report.c_str());
#endif
}

std::uint64_t tag_fingerprint(std::vector<std::uint32_t>& tags) {
    std::sort(tags.begin(), tags.end());
    tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
    std::uint64_t hash = fnv_offset;
    for(auto tag : tags) {
        for(int shift : {16, 8, 0}) {
            hash ^= std::uint8_t((tag >> shift) & 0xffU);
            hash *= fnv_prime;
        }
    }
    return hash;
}
} // namespace

void audit_country_file(char const* input, std::size_t input_len, std::vector<std::uint32_t> native_tags) {
    if(input == nullptr && input_len != 0)
        return;
    alice_country_audit_summary_v1 rust{};
    auto const result = alice_country_audit_v1(
        reinterpret_cast<std::uint8_t const*>(input), input_len, &rust);
    if(result != 0 || rust.abi_version != 1) {
        std::ostringstream msg;
        msg << "[Rust country shadow] ABI call failed; native loader unaffected (status="
            << result << ", version=" << rust.abi_version << ")\n";
        log_report(msg.str());
        return;
    }
    auto const native_hash = tag_fingerprint(native_tags);
    bool const match = native_tags.size() == rust.country_count && native_hash == rust.tags_fnv1a64;
    std::ostringstream msg;
    msg << "[Rust country shadow] C++ unique tags=" << native_tags.size()
        << ", Rust unique tags=" << rust.country_count
        << ", Rust errors=" << rust.error_count
        << ", warnings=" << rust.warning_count
        << ", tag-set parity=" << (match ? "MATCH" : "MISMATCH")
        << "; native loader unchanged\n";
    log_report(msg.str());
}

namespace {
struct registry_apply_context {
    parsers::error_handler& err;
    parsers::scenario_building_context& scenario;
};

std::int32_t apply_country_registry_entry(
    void* opaque,
    std::uint8_t const* tag,
    std::size_t tag_length,
    std::uint8_t const* country_file,
    std::size_t country_file_length,
    std::int32_t line) {
    if(opaque == nullptr || tag == nullptr || country_file == nullptr)
        return -1;
    auto& apply = *static_cast<registry_apply_context*>(opaque);
    // This method is the existing native state mutation path.  The Rust
    // implementation owns only tokenisation/entry ordering; it neither owns
    // nor retains C++ world objects.
    parsers::national_identity_file native_sink;
    native_sink.any_value(
        std::string_view(reinterpret_cast<char const*>(tag), tag_length),
        parsers::association_type::eq_default,
        std::string_view(reinterpret_cast<char const*>(country_file), country_file_length),
        apply.err,
        line,
        apply.scenario);
    return 0;
}
} // namespace

bool load_country_registry(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::scenario_building_context& context) {
    if(input == nullptr && input_len != 0)
        return false;

    registry_apply_context apply{err, context};
    alice_country_registry_summary_v2 rust{};
    auto const result = alice_country_registry_visit_v2(
        reinterpret_cast<std::uint8_t const*>(input), input_len,
        &apply_country_registry_entry, &apply, &rust);
    if(result != 0 || rust.abi_version != 2) {
        std::ostringstream msg;
        msg << "[Rust country registry] ABI call failed (status=" << result
            << ", version=" << rust.abi_version << "); native fallback was not used\n";
        log_report(msg.str());
        return false;
    }

    std::ostringstream msg;
    msg << "[Rust country registry] loaded " << rust.entry_count
        << " source entries (" << rust.country_count << " unique valid tags; Rust diagnostics: "
        << rust.error_count << " errors, " << rust.warning_count << " warnings)\n";
    log_report(msg.str());
    return true;
}

namespace {
constexpr std::uint32_t country_definition_color = 1;
constexpr std::uint32_t country_definition_government_color = 2;
constexpr std::uint32_t country_definition_template = 3;
constexpr std::uint32_t country_definition_party = 4;
constexpr std::uint32_t country_definition_unit_names = 5;
constexpr std::uint32_t country_definition_graphical_culture = 6;

struct definition_apply_context {
    parsers::error_handler& err;
    parsers::country_file_context& country;
};

bool consume_group_open(std::string_view source, parsers::token_generator& gen) {
    if(source.empty())
        return false;
    return gen.get().type == parsers::token_type::open_brace;
}

std::int32_t apply_country_definition_command(
    void* opaque,
    std::uint32_t kind,
    std::uint8_t const* key,
    std::size_t key_length,
    std::uint8_t const* value,
    std::size_t value_length,
    std::uint32_t colour,
    std::int32_t line) {
    if(opaque == nullptr || key == nullptr || value == nullptr)
        return -1;
    auto& apply = *static_cast<definition_apply_context*>(opaque);
    auto const key_text = std::string_view(reinterpret_cast<char const*>(key), key_length);
    auto const value_text = std::string_view(reinterpret_cast<char const*>(value), value_length);
    parsers::country_file native_sink;

    switch(kind) {
    case country_definition_color:
        native_sink.color(parsers::color_from_3i{colour}, apply.err, line, apply.country);
        return 0;
    case country_definition_government_color:
        native_sink.any_group(key_text, parsers::color_from_3i{colour}, apply.err, line, apply.country);
        return 0;
    case country_definition_template:
        native_sink.template_(parsers::association_type::eq_default, value_text, apply.err, line, apply.country);
        return 0;
    case country_definition_party: {
        parsers::token_generator gen(value_text.data(), value_text.data() + value_text.size());
        if(!consume_group_open(value_text, gen)) {
            apply.err.accumulated_errors += "Rust country definition party is missing an opening group in file "
                + apply.err.file_name + " line " + std::to_string(line) + "\n";
            return 0;
        }
        parsers::make_party(gen, apply.err, apply.country);
        return 0;
    }
    case country_definition_unit_names: {
        parsers::token_generator gen(value_text.data(), value_text.data() + value_text.size());
        if(!consume_group_open(value_text, gen)) {
            apply.err.accumulated_errors += "Rust country definition unit_names is missing an opening group in file "
                + apply.err.file_name + " line " + std::to_string(line) + "\n";
            return 0;
        }
        parsers::make_unit_names_list(key_text, gen, apply.err, apply.country);
        return 0;
    }
    case country_definition_graphical_culture:
        native_sink.graphical_culture(parsers::association_type::eq_default, value_text, apply.err, line, apply.country);
        return 0;
    default:
        return -1;
    }
}
} // namespace

bool load_country_definition(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::country_file_context& context) {
    if(input == nullptr && input_len != 0)
        return false;

    definition_apply_context apply{err, context};
    alice_country_definition_summary_v1 rust{};
    auto const result = alice_country_definition_visit_v1(
        reinterpret_cast<std::uint8_t const*>(input), input_len,
        &apply_country_definition_command, &apply, &rust);
    if(result != 0 || rust.abi_version != 1) {
        std::ostringstream msg;
        msg << "[Rust country definition] ABI call failed (status=" << result
            << ", version=" << rust.abi_version << "); native fallback was not used\n";
        log_report(msg.str());
        return false;
    }

    if(rust.error_count != 0) {
        err.accumulated_errors += "Rust country definition parser reported " + std::to_string(rust.error_count)
            + " invalid item(s) in " + err.file_name + "\n";
    }
    std::ostringstream msg;
    msg << "[Rust country definition] applied " << rust.command_count
        << " outer commands (Rust diagnostics: " << rust.error_count
        << " errors, " << rust.warning_count << " warnings)\n";
    log_report(msg.str());
    return true;
}

namespace {
struct history_apply_context {
    parsers::error_handler& err;
    parsers::country_history_context& history;
};

std::int32_t apply_country_history_statement(
    void* opaque,
    std::uint8_t const* source,
    std::size_t source_length,
    std::int32_t line,
    std::uint8_t in_dated_block) {
    if(opaque == nullptr || (source == nullptr && source_length != 0))
        return -1;
    auto& apply = *static_cast<history_apply_context*>(opaque);

    // The generated native parser reports line numbers relative to the input
    // span. Prefixing blank lines retains diagnostics from the original file
    // while Rust owns date selection and statement ordering. Each callback is
    // a complete source statement (including braces for nested groups).
    std::string statement;
    if(line > 1)
        statement.assign(size_t(line - 1), '\n');
    statement.append(reinterpret_cast<char const*>(source), source_length);
    parsers::token_generator gen(statement.data(), statement.data() + statement.size());
    auto const previous_dated = apply.history.in_dated_block;
    apply.history.in_dated_block = in_dated_block != 0;
    parsers::parse_country_history_file(gen, apply.err, apply.history);
    apply.history.in_dated_block = previous_dated;
    return 0;
}
} // namespace

bool load_country_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::country_history_context& context) {
    if(input == nullptr && input_len != 0)
        return false;

    auto const ymd = context.outer_context.state.current_date.to_ymd(context.outer_context.state.start_date);
    history_apply_context apply{err, context};
    alice_country_history_visit_summary_v1 rust{};
    auto const result = alice_country_history_visit_v1(
        reinterpret_cast<std::uint8_t const*>(input), input_len,
        std::uint16_t(ymd.year), std::uint8_t(ymd.month), std::uint8_t(ymd.day),
        &apply_country_history_statement, &apply, &rust);
    if(result != 0 || rust.abi_version != 1) {
        std::ostringstream msg;
        msg << "[Rust country history] ABI call failed (status=" << result
            << ", version=" << rust.abi_version << "); native fallback was not used\n";
        log_report(msg.str());
        return false;
    }
    if(rust.error_count != 0) {
        err.accumulated_errors += "Rust country history parser reported " + std::to_string(rust.error_count)
            + " syntax error(s) in " + err.file_name + "\n";
    }
    std::ostringstream msg;
    msg << "[Rust country history] applied " << rust.event_count
        << " source statements (" << rust.applied_date_blocks << " active date groups, "
        << rust.skipped_future_blocks << " future groups; Rust diagnostics: "
        << rust.error_count << " errors, " << rust.warning_count << " warnings)\n";
    log_report(msg.str());
    return true;
}

namespace {
struct province_history_apply_context {
    parsers::error_handler& err;
    parsers::province_file_context& history;
};

std::int32_t apply_province_history_statement(
    void* opaque,
    std::uint8_t const* source,
    std::size_t source_length,
    std::int32_t line,
    std::uint8_t in_dated_block) {
    if(opaque == nullptr || (source == nullptr && source_length != 0))
        return -1;
    auto& apply = *static_cast<province_history_apply_context*>(opaque);
    std::string statement;
    if(line > 1)
        statement.assign(size_t(line - 1), '\n');
    statement.append(reinterpret_cast<char const*>(source), source_length);
    parsers::token_generator gen(statement.data(), statement.data() + statement.size());
    // Date groups have already been selected and unwrapped by Rust. The native
    // province parser applies their children identically at top level.
    (void)in_dated_block;
    parsers::parse_province_history_file(gen, apply.err, apply.history);
    return 0;
}
} // namespace

bool load_province_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::province_file_context& context) {
    if(input == nullptr && input_len != 0)
        return false;
    auto const ymd = context.outer_context.state.current_date.to_ymd(context.outer_context.state.start_date);
    province_history_apply_context apply{err, context};
    alice_province_history_visit_summary_v1 rust{};
    auto const result = alice_province_history_visit_v1(
        reinterpret_cast<std::uint8_t const*>(input), input_len,
        std::uint16_t(ymd.year), std::uint8_t(ymd.month), std::uint8_t(ymd.day),
        &apply_province_history_statement, &apply, &rust);
    if(result != 0 || rust.abi_version != 1) {
        std::ostringstream msg;
        msg << "[Rust province history] ABI call failed (status=" << result
            << ", version=" << rust.abi_version << "); native fallback was not used\n";
        log_report(msg.str());
        return false;
    }
    if(rust.error_count != 0) {
        err.accumulated_errors += "Rust province history parser reported " + std::to_string(rust.error_count)
            + " syntax error(s) in " + err.file_name + "\n";
    }
    std::ostringstream msg;
    msg << "[Rust province history] applied " << rust.event_count
        << " source statements (" << rust.applied_date_blocks << " active date groups, "
        << rust.skipped_future_blocks << " future groups; Rust diagnostics: "
        << rust.error_count << " errors, " << rust.warning_count << " warnings)\n";
    log_report(msg.str());
    return true;
}

namespace {
struct pop_history_apply_context {
    parsers::error_handler& err;
    parsers::scenario_building_context& scenario;
};

std::int32_t apply_pop_history_statement(
    void* opaque,
    std::uint8_t const* source,
    std::size_t source_length,
    std::int32_t line) {
    if(opaque == nullptr || (source == nullptr && source_length != 0))
        return -1;
    auto& apply = *static_cast<pop_history_apply_context*>(opaque);
    // Preserve original diagnostics while sending each complete root
    // `province_id = { ... }` statement through the established native sink.
    std::string statement;
    if(line > 1)
        statement.assign(size_t(line - 1), '\n');
    statement.append(reinterpret_cast<char const*>(source), source_length);
    parsers::token_generator gen(statement.data(), statement.data() + statement.size());
    parsers::parse_pop_history_file(gen, apply.err, apply.scenario);
    return 0;
}
} // namespace

bool load_pop_history(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::scenario_building_context& context) {
    if(input == nullptr && input_len != 0)
        return false;
    pop_history_apply_context apply{err, context};
    alice_pop_history_visit_summary_v1 rust{};
    auto const result = alice_pop_history_visit_v1(
        reinterpret_cast<std::uint8_t const*>(input), input_len,
        &apply_pop_history_statement, &apply, &rust);
    if(result != 0 || rust.abi_version != 1) {
        std::ostringstream msg;
        msg << "[Rust pop history] ABI call failed (status=" << result
            << ", version=" << rust.abi_version << "); native fallback was not used\n";
        log_report(msg.str());
        return false;
    }
    if(rust.error_count != 0) {
        err.accumulated_errors += "Rust pop history parser reported " + std::to_string(rust.error_count)
            + " syntax error(s) in " + err.file_name + "\n";
    }
    std::ostringstream msg;
    msg << "[Rust pop history] applied " << rust.event_count
        << " source statements (Rust diagnostics: " << rust.error_count
        << " errors, " << rust.warning_count << " warnings)\n";
    log_report(msg.str());
    return true;
}

namespace {
struct oob_apply_context { parsers::error_handler& err; parsers::oob_file_context& oob; };
std::int32_t apply_oob_statement(void* opaque, std::uint8_t const* source, std::size_t length, std::int32_t line) {
    if(opaque == nullptr || (source == nullptr && length != 0)) return -1;
    auto& apply = *static_cast<oob_apply_context*>(opaque);
    std::string statement;
    if(line > 1) statement.assign(size_t(line - 1), '\n');
    statement.append(reinterpret_cast<char const*>(source), length);
    parsers::token_generator gen(statement.data(), statement.data() + statement.size());
    parsers::parse_oob_file(gen, apply.err, apply.oob);
    return 0;
}
} // namespace

bool load_oob_file(char const* input, std::size_t input_len,
        parsers::error_handler& err, parsers::oob_file_context& context) {
    if(input == nullptr && input_len != 0) return false;
    oob_apply_context apply{err, context};
    alice_oob_file_visit_summary_v1 rust{};
    auto const result = alice_oob_file_visit_v1(reinterpret_cast<std::uint8_t const*>(input), input_len,
        &apply_oob_statement, &apply, &rust);
    if(result != 0 || rust.abi_version != 1) return false;
    if(rust.error_count != 0)
        err.accumulated_errors += "Rust OOB parser reported " + std::to_string(rust.error_count) + " syntax error(s) in " + err.file_name + "\n";
    return true;
}
} // namespace rust_data_shadow
