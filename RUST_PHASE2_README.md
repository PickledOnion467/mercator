# Phase 2: Victoria II script tree in Rust

**Prerequisite:** Apply the Phase 1 correction ZIP and verify that
`cargo test --manifest-path rust/alice-lexer/Cargo.toml` and
`python rust/tools/check_lexer_parity.py` both pass.

This overlay adds `rust/alice-script/`, a standalone parser that turns the
existing byte-for-byte-compatible Rust lexer output into a **generic syntax
tree**. It follows the four script-item forms described in the original
`docs/parser_generator.md`: associations to values, associations to groups,
free values, and free groups. It preserves the exact original bytes and
source locations, supports `=`, `==`, `<`, `<=`, `>`, `>=`, `!=`, `<>`, and
reports malformed structures instead of crashing.

No original C++ source files are modified by this phase. **The new parser is
not yet connected to Alice's generated, typed data loaders and does not
alter in-game behavior.** We will only wire it into the game after passing
its own tests and comparing interpretations of selected game files.

## Run in PowerShell at the Project-Alice-1.1.4 directory

```powershell
cargo test --manifest-path rust/alice-script/Cargo.toml
cargo run --manifest-path rust/alice-script/Cargo.toml --bin alice-script-inspect -- assets/alice.gui
cargo run --manifest-path rust/alice-script/Cargo.toml --bin alice-script-inspect -- assets/alice.gfx
```

For a Victoria II file from your installation, provide the file path at the
end of the second command (place in double quotes if it contains spaces).
Do not commit or redistribute Paradox game assets.

### Technical boundaries

- This parser is byte-preserving rather than UTF-8-only: `Span::bytes()`
  returns original file bytes, with surrounding quotes stripped consistently
  with Project Alice's original tokenizer.
- The arena contains entries in lexical order, with parent indices for
  nested groups. `Document::children_of` is a convenience O(n) scan, not
  optimized for hot-loop gameplay yet.
- Generic syntax parsing is **not** the same as replacing the generated
  C++ type-specific parser or implementing Victoria II economics.
- Error tolerance is a new tool intended for diagnostics and modding;
  compatibility with malformed original files needs further validation.
- This phase has no additional third-party Rust dependencies: it depends
  only on the local `alice-lexer` crate.

### License

Project Alice-derived work is provided under the source archive's GPL-3.0
license. Original Victoria II game assets are not included.
