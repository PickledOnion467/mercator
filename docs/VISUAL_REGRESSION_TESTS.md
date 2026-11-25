# Visual regression tests

## Automated OpenGL tests

Run a Release build configured with the pinned SDK and with the installed EU4 path set in CMake.

```powershell
cmake --build build-engine --config Release --target Alice --parallel 4
ctest --test-dir build-engine -C Release --output-on-failure -R '^mercator_gpu_'
ctest --test-dir build-engine -C Release --output-on-failure -R '^mercator_gpu_' --repeat until-fail:3
```

`mercator_gpu_synthetic` covers raster orientation, ID lookup, picking while panning and zooming, and border composition with a synthetic raster. `mercator_gpu_eu4` covers the original world dimensions, known capital and sea IDs, exact unlit historical country colors, interactive picking, camera wrapping, resize, fullscreen, simulated DPI changes at 96, 144 and 192, graphical panels and map labels. New checks use an elevated Alpine province with an authoritative bitmap ID, a close-in terrain atlas framebuffer sample, Rhine/Danube/Nile/Seine/Thames/Ganges source river pixels, a rendered Seine sample, and two times of the Pacific wave shader. A fixed projected cursor point survives a relief-aware zoom. Each of the 19 diagnostic modes is compared against its palette and province pick at Paris. Additional framebuffer tests check known authored RGB values, separate development components, overlapping climate, and installed sea memberships. The forest fixture compares a captured patch while tree tint is enabled and disabled. The label fixture requires the installed font and verifies a change in the Paris label region. Synthetic visibility checks cover the visible, unobserved, and unexplored states and clearing the mask. The installed test round-trips the analytical heightfield inverse across several columns and zoom displacements.

Exact comparisons are used for deliberately unlit palette pixels. Other tests exercise geometry, color regions and comparisons with an individual effect disabled. Driver-specific or native-game whole-frame pixel equality has not been assumed.

`mercator_gpu_water_runtime` runs the ordinary continuous render-and-present loop, exercises five fixed cameras, checks the water sampler slots and clock, and rejects recordings without sustained multi-level RGB changes. It needs the installed EU4 data. See [water animation validation](WATER_ANIMATION_VALIDATION.md).

## Reproducible screenshots

```powershell
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\captures"
```

A hidden Win32 preview captures the map without the UI dock. It records 19 cameras in political and terrain modes, including a close Lombardy reference, on 11 November 1444. Default images are 1100×590. Each frame records the anchor, zoom, pitch, eye height and scene settings in `captures.tsv`. Set `MERCATOR_CAMERA_ORTHO=1` for a paired overhead capture at the same targets. The command requires the renderer's local EU4 installation. Isolate local save data and renderer output with `MERCATOR_DATA_DIR`.

Set `MERCATOR_PARITY_SIZE` to a value such as `2560x1440` for an offscreen color and depth framebuffer at that map size. The renderer records the dimensions in every manifest row. These measurements exclude desktop presentation. Leave the setting unset for the default window back buffer.

The terrain shader fixture covers four-by-four atlas cell layout, authored mip selection, diffuse-alpha blend weights, normal direction, wrapping and special terrain roles. The installed vanilla regression checks Alpine material detail. The installed total conversion command also emits a terrain close-up when it finds a visible atlas material and can verify both diffuse and normal contributions.

The shared lighting fixture verifies directional and ambient diffuse terms, geographic and object normal axes, mask alpha, camera-dependent highlights and OpenGL sRGB readback. Stock capture manifests record the resolved sun and attachment encoding. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

Set `MERCATOR_VEGETATION_CAPTURE=1` with `--eu4-map-parity` to add nine regional forest views, a Siberian political canopy toggle, and same-camera July and October forest views. The `vegetation.tsv` manifest records per-level instance counts, submitted triangles and timings. The adaptive and finest passes use the same placement filter. [Vegetation rendering](VEGETATION_RENDERING.md).

The same fixtures verify political atlas luminance, terrain-only rendering in Central Sahara and the Falklands, exact historical controller color inside Marwar stripes, and original province IDs across those changes. The installed test emits `eu4-marwar-occupation.bmp` alongside `eu4.bmp`.

The border fixture exercises shared-edge curvature, selected-province and selected-country outlines in both rendering paths, and original raster picking. The installed EU4 test compares close international border pixels with and without the resolved DDS pair and emits `eu4-international-border.bmp`. It also verifies maximum-zoom land and water picking at Liguria and Lake Superior and captures both edges.

For paired Mercator runs, use the same resolution, manifest rows, driver and game installation and keep the rendered files outside source control. Review low-zoom coastlines, high-zoom terrain detail, scene borders and the date-line seam. To add a paired vanilla capture, record the original camera and graphics settings along with the date, mode, screenshot dimensions, center landmark and approximate zoom. Projection and material differences make a native-game whole-image checksum unsuitable.

Each capture also records country-label count and build time in `captures.tsv`. The accepted country tags, label size, total turn, glyph count and screen bounds appear in `labels.tsv`. The synthetic GPU test exercises bent territories, disconnected islands and the wrapped route. The installed GPU test checks the France framebuffer and fixed-camera reuse, then checks land containment and collision for 18 historical countries across up to five zoom levels. [Country label rendering](COUNTRY_LABEL_RENDERING.md).

The live vanilla inspection and the local menu screenshots provide qualitative references in [the comparison matrix](MAP_PARITY.md). The landmark-fitted Caribbean and East Asia comparisons now use the same 3440×1440 image dimensions and the 11 November 1444 political scenario. The optional reference dataset records residuals and includes an unmatched-date Mediterranean menu terrain capture at a closer scale. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

Set `MERCATOR_SURFACE_PROBES=1` with `--eu4-map-parity` to produce 19 OpenGL diagnostic layers, texture bindings, and CPU/GPU picking samples. The extra refraction layer requires `MERCATOR_WATER_REFRACTION=1` to show the rendered seabed. The synthetic case exercises compact province IDs, and the installed-map test checks exact height, terrain and river bytes and moving water normals. The capture can also use a native-landmark-fitted camera. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

## Pinned SDK tests in the Visual Studio build

The engine's generated SDK subproject uses the same MSVC runtime for its library, tools and test executables. The normal Alice target still builds just the library. From a Visual Studio developer prompt, build the SDK test targets and run them with the preview tests.

```powershell
msbuild build-engine/mercator-eu4-sdk/MercatorEU4SDK.slnx '/t:map_tests;script_tests;history_tests;data_files_tests' /p:Configuration=Release /p:Platform=x64
ctest --test-dir build-engine -C Release --output-on-failure -R '^(mercator_gpu_.*|launcher_tests|map_tests|script_tests|history_tests|data_files_tests)$'
```

Set `MERCATOR_SEASON_CAPTURE=1` with `--eu4-map-parity` for four fixed-date Agan views, January snow and lighting toggles, and Inner Kongo controls. The installed test checks the original province IDs and climate classes at the two anchors, then compares the rendered pixels while independently toggling snow and regional light. The synthetic test checks the date timeline and field averaging. [Seasonal rendering](SEASONAL_RENDERING.md).

Set `MERCATOR_GROUND_CAPTURE=1` to capture Cairo and Kalahari with the ground-object layer toggled at the same camera. The installed fixture compares their framebuffers and checks the original province IDs. The mod smoke test can use the same option to verify a mod-supplied geometry and material binding. [Map object compatibility](MODEL_COMPATIBILITY.md).

Set `MERCATOR_STATIC_CAPTURE=1` to render all 21 static and ordinary views at the same overhead camera. The capture writes `static-modes.tsv` for both vanilla and explicit mod layers. [Static map modes](MAP_MODE_SUPPORT.md).

Set `MERCATOR_VISIBILITY_CAPTURE=1` to add fixed-camera frames of animated fog, terra incognita, a discovery fade, and an observer change. The synthetic GPU test verifies the three visibility states and transition continuity. The installed test verifies noise motion, stationary terra incognita, stable province picking and label cache behavior at Paris. [Visibility rendering](VISIBILITY_RENDERING.md).

The `mercator_gpu_water_refraction` test runs the opt-in shader on installed game data. It verifies the half-resolution target, its reuse across wave time, rebuilding on a camera move, and source-ID picking with refraction on and off. [Experimental water refraction](WATER_REFRACTION.md).

## Installed total conversion smoke test

```powershell
& .\build-engine\Release\Mercator.exe --eu4-map-mod "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" --layer "D:\path\to\mod\descriptor.mod" "D:\path\to\mod" "C:\path\to\modded.bmp"
```

Supply additional `--layer` triples with dependencies first and higher-priority overrides last. With an output argument, the hidden preview samples the historical palette and raster ID at country capitals, writes a report and captures the political and available terrain views. Omit the output argument to open the interactive modded preview. Run with `MERCATOR_MOD_GRAPHICS_CAPTURE=1` to record resolved textures and font sources and add fixed-camera water, label and city captures. Set `MERCATOR_MOD_TRACE=1` to write a separate import and initialization trace. Smoke tests were run with the Steam Workshop Anbennar (1385440355) and Elder Scrolls Universalis (1449952810) layers. After the resolver change, the 36 vanilla frames were reproduced to within one 8-bit channel step on one pixel, a difference also observed between repeated runs of the prior build.

When CMake finds a Python 3 interpreter, `mercator_gpu_mod_graphics` generates a temporary 769×385 map and two mods with the standard library. It verifies original province IDs, a changed sun direction, terrain, ground decoration, a standalone graphical culture, a higher-priority mesh binding, water assets and a declared font DDS. It compares the enabled and disabled framebuffer for the probed labels, models and landmark. [Graphical mod compatibility](GRAPHICAL_MOD_COMPATIBILITY.md).
