# Changelog

## Recovery milestone

- Restored the recovered local engine work and built against its preserved CMake configuration.
- Resolved the launcher and crash debugger beside the executable and corrected the Linux title.
- Matched the save editor's Rust, texture and LLVM build dependencies to the engine.
- Preserved the game module and its synthetic fixtures. Explicitly initialized diplomatic points in the round-trip fixture to avoid triggering legacy migration.
- Documented isolation evidence, baseline failures, engine architecture and the draft SDK boundary.
