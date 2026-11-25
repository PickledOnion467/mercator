# World preview

On Windows, run the recovered Release executable with an absolute engine source or asset root:

    Mercator.exe --synthetic-map ENGINE_ASSET_ROOT [CAPTURE.bmp]

Without a capture argument the window is interactive. Use left click to select a province, middle drag or arrows to pan, wheel to zoom, and Home to fit. In synthetic mode Space advances the module date. S and L round-trip the existing save section in memory.

The capture argument runs a hidden WGL test. It reads samples from the actual framebuffer and checks selection against the CPU raster, including after pan and zoom. It also checks that loading restores the date and save checksum, then records an OpenGL benchmark in a sidecar .txt file. Synthetic mode uses an odd-width 129 by 61 raster so the RG8 upload tests unpack alignment.

This opt-in path reuses Alice's WGL wrapper, tessellated land mesh, map vertex shader, packed province texture and flat-camera transform. A small political fragment stage replaces the normal game texture dependencies in preview mode. The ordinary game startup and existing graphics pipeline remain separate.

The Windows Release smoke passed on OpenGL 4.6, AMD Radeon RX 9070 GRE. The first run initialized in 192 ms, averaged 0.167 ms per synchronized draw, and peaked at 192 MB process working set. This is an isolated map workload.

Use an isolated TEMP and MERCATOR_DATA_DIR. The preview mode does not start the launcher, audio, multiplayer or Victoria II simulation.

## EU4 snapshot

The integration branch uses the independent SDK at cfcdf6b97646281e1ef9b719b9faccc657c8a4c5. Clone or export a separate Git checkout and detach it at that revision. CMake requires an exact revision with clean tracked files. The original working SDK tree is not a build dependency.

    cmake -S . -B build-engine -DMERCATOR_EU4_SDK=<path-to-pinned-checkout>
    cmake --build build-engine --config Release --target Alice
    Mercator.exe --eu4-map ENGINE_ASSET_ROOT EU4_INSTALLATION [CAPTURE.bmp]

Leave MERCATOR_EU4_SDK empty for an engine-only build. Both preview modes share the map rendering backend. The EU4 mode opens the 11 November 1444 snapshot. Click a province to see its English name, original ID, owner and flag, culture, religion, base tax, production, manpower, trade good, terrain, area and region. Choose a country from the list or click **Select owner** to focus its capital and set the preview's selected country. **Capitals** toggles the map markers. Use **Fit map** or Home to return to the world view, F11 for borderless fullscreen, and M to switch between political and terrain views when the local terrain textures are available.

For the two GPU CTest checks configure MERCATOR_GPU_TESTS=ON and, for EU4, set MERCATOR_EU4_TEST_DATA to the vanilla installation. Run:

    ctest --test-dir build-engine -C Release -R "^mercator_gpu_" --output-on-failure

The tests use a hidden WGL window and read pixels from the back buffer. The EU4 check covers the original ID crosswalk, five capital locations and ownership colors, an ocean sample, localized details, selection by list and by province owner, flag decoding, mouse picking across zooms, wrap during drag, window resizing, and fullscreen restoration. It sends simulated DPI change messages at 96, 144 and 192 DPI and checks native control bounds and flag sizes. Physical display transitions are unverified. The optional capture run writes political, capital, terrain, site and native interface BMPs. Press N in the preview to toggle country names. The GPU test verifies that the localized country label affects the framebuffer near Paris. Use **Terrain** to switch map mode. Check **Sites** and zoom in to see city dots, blue port diamonds, and orange fort squares. The test checks the Stockholm city and port positions and a fort marker at Genoa. See [EU4 preview asset compatibility](EU4_ASSET_COMPATIBILITY.md) for supported resources and open formats.

The province panel's development icon is resolved through the installed `provinceview.gui` and `provinceview.gfx`. It appears beside the sum of base tax, production and manpower when the sprite is available.

The Windows Release integration check passed three consecutive launches per preview mode on OpenGL 4.6, AMD Radeon RX 9070 GRE. The last EU4 run imported the 5632 by 2048 raster and 3,925 represented provinces in 1.49 s, reached the interactive window state in 1.81 s, and peaked at 211 MiB of process working set. Sixty synchronized political map draws averaged 0.39 ms with overlays disabled. The full engine suite still reports the six previously recorded Victoria II-side failures.

Choose **Country** or press I for the selected country's historical profile. The profile shows capital, government, technology group, culture, religion and recorded ruler and heir, where available. Its government icon comes from the installed country-view atlas. Hover over the main controls for action-specific tooltips. Click the map or choose **Province** to return to province details.

See [EU4 preview rendering](EU4_PREVIEW_RENDERING.md) for border styles, water settings, toggles and terrain model controls.

## Calendar and preview saves

The EU4 calendar starts paused. **Run calendar** or Space starts and pauses it. **Slower** and **Faster** select one of four day intervals from 1 s to 125 ms. The calendar advances through the isolated module entry point with no gameplay update hooks. The map and province data remain the imported 1444 snapshot as the calendar advances. The calendar stops at the range limit for Alice's 16-bit date type. The window caps elapsed catch-up to 250 ms per iteration after a stall.

To enable **Save preview** and **Load preview**, set `MERCATOR_DATA_DIR` to an existing absolute folder dedicated to Mercator. The format stores the bookmark, day offset, country tag and selected speed in `world-preview.state`. Loading validates the version, bookmark, date, tag and speed and always resumes paused. This file is for the Mercator preview. The GPU regression checks pause, speed changes, sub-day timing, a persisted round trip and invalid input.
