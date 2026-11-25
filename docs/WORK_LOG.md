# Recovery work log

- Located and authenticated the original Claude checkout and separate backup manifest.
- Saved the pre-edit branch history, dirty source files and generated-header snapshot.
- Compiled the main game, launcher and debugger from the recovered CMake tree and repaired the save editor's targets.
- Reproduced legacy crashes against the backup, diagnosed a synthetic save migration mismatch and tested isolated direct launcher dispatch.
- Inspected the independent SDK public interfaces in read-only mode and drafted the import contract.

## 1444 map rendering pass

- Established a 36-image reproducible before/after suite in `cdafed9`. The two shared image links were unavailable, so the reference audit used the live vanilla lobby and local menu captures.
- Added a displaced heightmap, picking against the displaced mesh, macro normal lighting and installed terrain atlases in `d5a1da3`.
- Added shallow-water shading, noise-driven waves, vector river strokes, twelve static data modes and relief-aware cursor zoom in `3d4067f`.
- Loaded static PDX tangent and secondary-UV channels with optional normal/specular textures and installed tree tint in `66ed1c2`.
- Loaded the installed bitmap font with kerning in `d3c4449`. Refined river bends and used actual ownership to fit country labels in `623e5b8`. Added a synthetic visibility fixture, optimized map-copy culling and picking in `3515cf7`, then validated scenery culling and recorded timings and draw calls.
- Verified the pinned SDK against the installed Anbennar directory. Routed map graphics, fonts and flags through the same ordered file resolver and exercised the resulting engine preview in political and terrain modes.
- Retained both preview tags and the `cfcdf6b` SDK pin. See [the comparison matrix](MAP_PARITY.md) for observed differences and [the test instructions](VISUAL_REGRESSION_TESTS.md) for the repeatable suite.
