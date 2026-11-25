# Recovery build

Use CMake 4.4.4 on the existing `build-engine` tree. Its Visual Studio 18 2026 generator uses the installed x64 Build Tools instance under Program Files (x86), SDK 10.0.26100.0 and fetched source overrides in `.deps`. The CMake policy floor cached for older dependencies is 3.5. Preserve the generated parsers and data-container targets.

From the recovered checkout:

    cmake --build build-engine --config Release --target Alice launch_alice dbg_alice save_editor tests_project --parallel 4
    ctest --test-dir build-engine -C Release --output-on-failure

The target names are internal. To smoke-test a package, stage Mercator.exe, launch_mercator.exe and any shipped dependencies together. Run from an unrelated working directory with MERCATOR_DATA_DIR and TEMP pointed at disposable locations. The optional AliceIncremental target has independent translation-unit errors in MSVC and is outside this verified target set. Do not use the backup CMake tree for builds.
