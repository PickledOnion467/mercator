# Known issues

Six legacy tests crash with matching exit codes in the engine and the preserved Victoria II backup (batch-individual comparision, sim_none, sim_day, sim_week, sim_month and sim_year). Their root cause remains open. The optional AliceIncremental MSVC target fails on missing standalone declarations including embassy/influence commands and UI types. The normal unity game target builds separately. Multiplayer runtime verification remains outstanding.

## EU4 map preview

- The Mercator comparison has 18 reproducible cameras in both modes. The available vanilla inspection is qualitative, without matching field of view, zoom or image size.
- The preview projects a bounded relief mesh over the source map. Native camera perspective, tilt and per-zoom projection remain open.
- Water depth and river stroke widths are approximations. Screen-space shadows, cubemap reflections, complete river-mouth topology, seasonal vegetation and detailed geographical density comparisons remain open.
- Static material support is partial. Some buildings and trees use installed textures and tangent-space normals. Attachment hierarchies, seasonal lighting and graphical-culture and DLC variants are incomplete.
- Country labels use the installed font and sample actual ownership along candidate straight orientations. Curved baselines, complete interior fitting, original scaling and full Unicode coverage remain open.
- A renderer-only three-state visibility pass is tested synthetically. The country-specific exploration and observation producers, original fog materials and live occupation overlays remain open.
- Stock graphical resources are opened from the local installation. End-to-end graphical resolution of mod overlays and a rendered Anbennar engine test are pending. Terrain atlas indexing currently reflects the verified stock sheet.
- The optional random-new-world bitmap has unresolved duplicate-RGB ambiguity in the SDK. The standard historical map is the verified target.
- See [map parity](MAP_PARITY.md), [test coverage](VISUAL_REGRESSION_TESTS.md) and [rendering measurements](RENDERING_BENCHMARKS.md).
