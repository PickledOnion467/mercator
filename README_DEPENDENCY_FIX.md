# Project Alice v1.1.4 - historical dependency fetch fix

Only the following two CMake files are modified:

- dependencies/DataContainerGenerator/CMakeLists.txt
- dependencies/glew/CMakeLists.txt

Both preserve their original pinned GIT_TAG commit hash but set GIT_SHALLOW FALSE instead of GIT_SHALLOW 1.
This is required because shallow Git clones cannot reliably check out a specific commit hash.
The gameplay/Rust source is not modified.

Apply over the root of your Project-Alice-1.1.4 folder, then configure in a fresh build directory to avoid stale shallow clones:

cmake -S . -B build-rust-shadow-fixed -G "Visual Studio 18 2026" -A x64 -DCMAKE_GENERATOR_INSTANCE="C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools" -DALICE_RUST_DATA_SHADOW=ON -DALICE_USE_RUST_LEXER=OFF

If configuration succeeds:

cmake --build build-rust-shadow-fixed --config Release --target Alice --parallel 4
