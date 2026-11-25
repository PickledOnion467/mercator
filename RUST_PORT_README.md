# Project Alice 1.1.4 -> Rust: Phase 1 (script tokenizer)

This is the **actual Project Alice v1.1.4 source tree** with a small Rust port
integrated into it. It is not a finished Rust version of Victoria II. The game
continues to use its original C++ engine, map, economy, politics, military and
rendering. Only `parsers::token_generator::internal_next` has an optional Rust
replacement. The original implementation is retained in the same file.

## What was modified

- `rust/alice-lexer/`: Rust byte-tokenizer, a C ABI, CLI and 10 regression tests.
- `src/parsing/alice_rust_lexer.h`: C-compatible Rust interface (offsets, no
  heap allocations returned across the boundary).
- `src/parsing/parsers.cpp`: opt-in call to Rust, leaving native C++ as default.
- `CMakeLists.txt`: optional `-DALICE_USE_RUST_LEXER=ON` to build/link Rust.
- `rust/tools/check_lexer_parity.py`: differential tests using the **original
  C++ code extracted directly from this source tree** versus Rust, on six
  existing game files and 128 deterministic randomized binary inputs.
- `.github/workflows/build.yml`: new Rust test job.

Rust recognizes the old script syntax **without interpreting it as UTF-8**;
that is important because some Victoria II data is not UTF-8. It preserves
quoted text, comments, associations, token line numbers, and legacy edge cases.

## Windows prerequisites

1. Install **Rust** (stable, x86_64-pc-windows-msvc): https://rustup.rs/
2. Install Visual Studio 2022 with **Desktop development with C++**, CMake,
   and a Windows SDK. An existing Visual Studio Build Tools installation is
   also fine.
3. Install Python 3.9 or newer for the optional parity script.
4. Open a **Developer PowerShell for VS 2022** (so `cl.exe`, `cmake`, and `cargo`
   are available). Extract this complete project ZIP and `cd` into its root.

## Step 1: compile and test just the Rust component

```powershell
cargo test --manifest-path rust/alice-lexer/Cargo.toml
cargo run --manifest-path rust/alice-lexer/Cargo.toml --bin alice-lex-dump -- assets/alice.gui
```

The second command emits `kind<TAB>line<TAB>byte_offset<TAB>length` for each
script token. It is a diagnostic tool, **not the game executable**.

## Step 2: prove compatibility with the original C++ code

```powershell
python rust/tools/check_lexer_parity.py
```

This independently compiles the original tokenizer from `src/parsing/parsers.cpp`
using the available C++ compiler and compares every token to the Rust version.
You can also provide a Victoria II file path to test your own data:

```powershell
python rust/tools/check_lexer_parity.py "C:\path\to\Victoria 2\common\defines.lua"
```

No original Victoria II files are distributed here.

## Step 3: build Alice with Rust enabled (experimental)

Run in Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build-rust -G "Visual Studio 17 2022" -A x64 -DALICE_USE_RUST_LEXER=ON -DBUILD_TESTING=ON
cmake --build build-rust --config Release --target Alice
cmake --build build-rust --config Release --target tests_project
ctest --test-dir build-rust -C Release --output-on-failure
```

Project Alice's original CMake dependencies are fetched from GitHub when
configuring. Internet access is required for a fresh build. CMake compiles a
Release-mode Rust static library and links it into `Alice`, `AliceIncremental`
and `tests_project`. The first build can take a while.

If you want the fully original C++ implementation instead:

```powershell
cmake -S . -B build-cpp -G "Visual Studio 17 2022" -A x64 -DALICE_USE_RUST_LEXER=OFF -DBUILD_TESTING=OFF
cmake --build build-cpp --config Release --target Alice
```

The original executable still requires an installed copy of **Victoria II**
and its corresponding data to play; this source archive does not include those
proprietary assets.

## Correctness, current limits, and next steps

- The native reference tokenizer was compiled locally from this exact archive
  and produced 16,694 tokens for `assets/alice.gui` and 1,386 for
  `assets/alice.gfx`. The C++ opt-in adapter also compiled as an object.
- The byte-scanning behavior was compared with the C++ reference on 300
  deterministic random inputs using a Python translation of the algorithm.
- **Rust code was NOT compiled or executed in the packaging environment:**
  Rust/Cargo is not installed there; network access needed for downloading it
  was unavailable. Consequently, this package is an unverified Rust/C++
  integration, not a proven playable build.
- The original complete C++ project also could not be built there because
  CMake needed to fetch DataContainer from GitHub and networking was blocked.
- The next checkpoint is to run the Rust tests, the C++/Rust parity script and
  the Alice executable tests on Windows. Only after those pass should we start
  porting the full script AST, file loader and game state.

## Licenses

This is a derivative of Project Alice and remains subject to its bundled
GNU GPL version 3 license (`LICENSE`). The new Rust code is under GPL-3.0-only.
Paradox-owned Victoria II game data is not included and must be supplied by
users who have a legitimate installation of the original game.
