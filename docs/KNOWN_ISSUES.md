# Known issues

Six legacy tests crash with matching exit codes in the engine and the preserved Victoria II backup (batch-individual comparision, sim_none, sim_day, sim_week, sim_month and sim_year). Their root cause remains open. The optional AliceIncremental MSVC target fails on missing standalone declarations including embassy/influence commands and UI types. The normal unity game target builds separately. Multiplayer runtime verification remains outstanding.

## EU4 map preview

- The Mercator comparison has 18 reproducible cameras in both modes. The available vanilla inspection is qualitative, without matching field of view, zoom or image size.
- The preview projects a bounded relief mesh over the source map. Native camera perspective, tilt and per-zoom projection remain open.
- The stock reflection cubemap and live waves are active. Depth and river stroke widths remain approximations. Scene refraction, exact native water lighting, ice, river-mouth topology, seasonal vegetation and detailed geographical comparisons remain open.
- Static material support is partial. Some buildings and trees use installed textures and tangent-space normals. Attachment hierarchies, animated scenery, detailed city sprawl, and additional graphical culture and DLC variants are incomplete. [Map object compatibility](MODEL_COMPATIBILITY.md).
- Country labels fit curved routes over passable owned land. Open issues include exact native scaling and fading, repeat labels on disconnected territory, glyphs outside the installed ANSI atlas, and re-layout after future ownership changes. [Country label rendering](COUNTRY_LABEL_RENDERING.md).
- Three-state visibility, observer changes and transitions have synthetic and installed-map framebuffer coverage. Country-specific exploration and observation producers, the native terra incognita material, native visual comparison and live occupation updates remain open. [Visibility rendering](VISIBILITY_RENDERING.md).
- The installed Anbennar directory layer renders in Mercator. The current SDK pin accepts ordered directory layers and resolves model DDS references across those layers. ZIP mods, launcher playsets, arbitrary atlas layouts and different-size installed maps remain outside this verification.
- The optional random-new-world bitmap has unresolved duplicate-RGB ambiguity in the SDK. The standard historical map is the verified target.
- See [map parity](MAP_PARITY.md), [test coverage](VISUAL_REGRESSION_TESTS.md) and [rendering measurements](RENDERING_BENCHMARKS.md).
