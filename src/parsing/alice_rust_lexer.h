#pragma once

// Rust FFI for Project Alice v1.1.4 parser migration.
// Keep this layout aligned with rust/alice-lexer/src/lib.rs LexResult.
#include <cstddef>
#include <cstdint>

extern "C" {
struct alice_lex_result {
    std::size_t start;
    std::size_t length;
    std::size_t next_offset;
    std::int32_t line;
    std::uint32_t kind;
};

// data/length is the readable byte buffer. Offsets are relative to data.
// An unterminated quote can produce next_offset == length + 1.
alice_lex_result alice_lex_next(
    const std::uint8_t* data, std::size_t length,
    std::size_t offset, std::int32_t line);
}

static_assert(sizeof(alice_lex_result) == sizeof(std::size_t) * 3 + 8,
              "Rust lexer ABI layout changed");
