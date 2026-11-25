# Project Alice v1.1.4 -> Rust, Phase 4: first typed C++ integration

This overlay is applied **on top of Phases 1 (including fix), 2, and 3**.
It includes a new `rust/alice-data-ffi` crate, a versioned C-compatible API,
an optional CMake bridge into Alice's actual country-loading callsite, and a
standalone Rust-DLL test runner. **The normal C++ scenario loader is still the
source of truth.** Phase 4 is a read-only shadow comparison, not a simulation
rewrite. It does not require or distribute any proprietary Victoria II data.

## What is integrated

In `src/gamestate/system_state.cpp`, Alice's existing `parse_national_identity_file`
first populates the C++ scenario state exactly as before. With the new opt-in
`ALICE_RUST_DATA_SHADOW` build flag, the program also invokes Rust using the
**same in-memory bytes** already read through Alice's mod-aware filesystem.

Rust returns an ABI-versioned summary:
- number of unique valid country tags;
- error and warning counts from the Rust country parser;
- FNV-1a 64-bit hash over **sorted, unique, 3-byte country tags**.

C++ independently creates the hash from its country registry and writes a
`tag-set parity=MATCH` or `MISMATCH` report to stderr/clog (and the Windows debug output stream). Neither the Rust
summary nor a mismatch modifies the native scenario state. Note that tag-set
parity by itself does **not** validate per-country definitions, file paths,
province history, rendering, or game tick behavior.

The `ChildIndex::children` dead-code warning in Phase 3 is also cleaned up.

## Step 1: Rust tests (run first)

From PowerShell in your `Project-Alice-1.1.4` directory:

```powershell
cargo test --manifest-path rust/alice-data/Cargo.toml
cargo test --manifest-path rust/alice-data-ffi/Cargo.toml
python rust/tools/check_country_ffi.py
```

The last command builds and loads `alice_data_ffi.dll` through Python ctypes
and validates the live Rust C ABI (including return status and layout). Expected
final line: `SUCCESS: Phase 4 Rust country-audit C ABI passed all tests`.

## Step 2: Test *real* Victoria II content (recommended)

Project Alice source files and our synthetic mini-world are not a complete
Victoria II game dataset. If you have Victoria II on Steam, set `$vic2` to its
actual installation directory, for example:

```powershell
$vic2 = "C:\Program Files (x86)\Steam\steamapps\common\Victoria 2"
Test-Path "$vic2\common\countries.txt"
# Only continue if the check returns True.
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- countries "$vic2\common\countries.txt"
cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- validate "$vic2" 1836.1.1
```

A mod's merged/overlaid data is **not** independently resolved by Phase 3's
validator; only Phase 4's in-game shadow call receives the exact mod-aware
`countries.txt` bytes that C++ sees.

## Step 3: Opt in when building the actual C++ game (advanced)

You need the existing Alice C++ build prerequisites (Visual Studio 2022 C++
workload and other dependencies listed by Project Alice) as well as Rust.
Phase 4 does not install those or guarantee the entire game builds on your PC.
Use a **new CMake build folder** to avoid stale build flags.

```powershell
cmake -S . -B build-rust-shadow -DALICE_RUST_DATA_SHADOW=ON -DALICE_USE_RUST_LEXER=OFF
cmake --build build-rust-shadow --config Release --target Alice
```

If Project Alice's existing CMake presets/toolchains require a different
configuration, keep those settings and add only `-DALICE_RUST_DATA_SHADOW=ON`.
The opt-in switch is **OFF by default**, so normal builds remain unchanged.

For this phase you must leave `ALICE_USE_RUST_LEXER=OFF`. Each experimental
Rust staticlib currently embeds the lexer, and linking both simultaneously
could introduce duplicate Rust symbols. A later phase can merge the Rust
libraries into one combined staticlib.

When Alice actually builds and processes a scenario, inspect its console,
redirected stderr, or the Windows debugger Output window (Alice uses the GUI
subsystem, so a normal Windows launch may not show a console) for a line like:

```
[Rust country shadow] C++ unique tags=..., Rust unique tags=..., Rust errors=0, warnings=0, tag-set parity=MATCH; native loader unchanged
```

This is a **diagnostic**, not a modified save, replacement country loader or
completed Rust game engine. A mismatch must be investigated; it does not
necessarily imply a bad game install (e.g. Rust's stricter tag rules may differ
from the historical C++ behavior).

## Verification boundaries

- The C++ bridge compiled under GCC 20/C++20 in the preparation environment.
- The Python test script and overlay contents were checked locally.
- Cargo and the C++ game dependencies were unavailable here; Rust compilation,
  DLL test execution, and full Project Alice builds **must be run on your PC**.
- Do not publish proprietary Victoria II assets. The Alice-derived code keeps
  its GPL-3.0-only licensing requirements.
