# Claude Code handover

The recovered repository is `C:\Users\user\GrandStrategyProjects\Project-Alice-Engine`. Its branch was `engine/generic-core`, HEAD was `5df84ac7017505988518c3bde72a79002569107c`, and it had no remotes. The local `main` branch pointed to `faec1f6`. The four commits cover the baseline import, tracked Rust binary sources, initial isolation, and Mercator identity and extensions. The Claude project log identified the exact destination. The branch, build cache and executable names independently matched.

The separate original backup is `C:\Users\user\GrandStrategyProjects\Project-Backups\alice-v2-20261125`. It has a tree and a 20,414-line SHA-256 manifest. Recovery inspected the manifest and ran six relevant tests from the preserved backup binary. It did not rehash every backup file. The backup cache points to the protected original and must never be used to build.

The recovered change set contained an unstaged include in `tests/test_main.cpp` and untracked `src/extension/game_module.hpp` and `tests/module_tests.cpp`. The pre-edit recovery bundle, staged and unstaged patches, hash-verified copies of those files, generated headers and the build cache are in the Codex workspace under `work/mercator-recovery-5df84ac`. The ignored build and dependency directories remain in place.

The committed extension code includes indexed bitmap loading, identity and tick hooks. The uncommitted module interfaces and synthetic tests were preserved. Recovery fixed the launcher and crash-helper binary resolution, the Linux window title, the save editor's build dependencies and the synthetic save fixture. See the isolation and test records for what was actually exercised.
