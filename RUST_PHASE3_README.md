# Project Alice v1.1.4 -> Rust, Phase 3: Typed country and province data

Apply this **overlay ZIP** to the Project Alice v1.1.4 folder **after** installing
Phase 1 (lexer + corrections) and Phase 2 (generic script parser). It adds a new,
standalone Rust crate in `rust/alice-data/`. It does not remove, modify, or
compile out the C++ scenario loader. Your game should still build using its
original C++ implementation until an explicit later integration phase.

## What is implemented

- `common/countries.txt` -> typed `CountryRegistry`, including duplicate tag,
  reserved tag, and invalid tag diagnostics. The source's optional
  `dynamic_tags` setting is intentionally skipped as in v1.1.4.
- `history/provinces/.../*.txt` -> typed `ProvinceHistory` snapshot at a
  requested game date. Supports `owner`, `controller`, `add_core`,
  `remove_core`, `trade_goods`, `terrain`, `life_rating`, `colony`/`colonial`,
  `is_slave`, and the five named provincial buildings (`railroad`, `fort`,
  `naval_base`, `bank`, `university`).
- Date blocks are applied in **file order** when their date is on/before the
  requested snapshot. This follows v1.1.4's `enter_dated_block` behavior.
- References to undefined country tags in *applied* province history are
  reported with file and line number (also detecting references later
  superseded by another dated change).
- Unknown or more advanced province properties are **counted** as unsupported.
  They are NOT claimed to be fully loaded (notably state buildings, RGO
  distributions, party loyalty, POPs and triggers).
- Raw country filenames and resource names are retained as bytes, to avoid
  corrupting Windows-1252 game files. Text displayed in the CLI is lossy UTF-8
  for presentation only.

Source references: `src/parsing/parser_defs.txt` (sections `national_identity_file`
and `province_history_file`), `src/parsing/provinces_parsing.cpp`
(`enter_dated_block`, `province_history_file::*`), and
`src/parsing/nations_parsing.cpp` (`national_identity_file::any_value`).

## Run the Rust tests first

Open PowerShell in your `Project-Alice-1.1.4` directory:

```powershell
cargo test --manifest-path rust/alice-data/Cargo.toml
```

Then test using the **synthetic** (not copyrighted Victoria II) mini-world:

```powershell
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- validate rust/alice-data/tests/fixtures/vic2-mini 1836.1.1
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- validate rust/alice-data/tests/fixtures/vic2-mini 1841.1.1
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- province "rust/alice-data/tests/fixtures/vic2-mini/history/provinces/Europe/1 - Sample Albion.txt" 1841.1.1
```

The test mini-world has three tags and two province history files. Expected
result: zero validation errors, and the province changes from ENG to FRA in
1840. The validator reports skipped/applied blocks and unsupported fields.

## Optional: Test your actual Victoria II installation

The Alice source repository is **not** a substitute for the commercial base
Victoria II data. If Victoria II is installed, set `$vic2` to its root folder.
For example, for the default Steam library location:

```powershell
$vic2 = "C:\Program Files (x86)\Steam\steamapps\common\Victoria 2"
Test-Path "$vic2\common\countries.txt"
# Continue only if Test-Path returns True.
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- countries "$vic2\common\countries.txt"
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- validate "$vic2" 1836.1.1
```

**Do not post or upload the commercial Victoria II data files to GitHub.** If
`Test-Path` returns False, find the correct Steam install folder first. A
modded installation may have extra overlays or missing base data. Phase 3 does
not yet implement Alice's mod-file overlay resolution, so apparent errors in
modded scenarios may not be genuine game problems.

## Honest limitations and verification status

- The first two phases have been tested on the user's Windows machine.
- The Phase 3 Rust code and synthetic fixtures are supplied for **first
  compilation/testing on that same machine**. This assistant environment
  currently has no Rust compiler, so Phase 3 has NOT been compiled here.
- Supported fields are only a subset of the original data structures. For
  example `rgo_distribution`, `state_building`, POP histories, date parsing
  quirks and country history require dedicated future work.
- Country tags are checked as exactly three ASCII alphanumeric characters
  and normalized to uppercase. This is a narrower assumption than the C++
  parser's general three-byte input; it fits the normal game data, but edge
  cases will need parity checks.
- The current prototype does not write `dcon::data_container`, run the Alice
  game with Rust state, or add new game mechanics.

## Planned next integration

After Phase 3 tests pass on actual game data, add a versioned C ABI for the
validated country registry and wire one C++ scenario-loading call site behind
an explicit build option. Compare its results on the same game files before
removing any C++ code.

Project Alice is GPL-3.0; derivative distributed code must honor its terms.
