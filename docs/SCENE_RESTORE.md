# Experimental scene color restore

`MERCATOR_SCENE_RESTORE=1` enables an independent OpenGL color pass after the map, boundaries, rivers and model draws. It copies the world viewport into a reusable RGBA8 texture. A fullscreen triangle applies the scenario's seasonal HSV and RGB profiles, followed by the 0.04–0.80 levels range declared by the installed `gfx/FX/restorescene.shader`. The launcher panel, labels and selection markers draw afterward. The visibility preview remains a separate overlay. Static data modes and raw GPU probes skip scene restore.

Mercator now reads both the HSV and RGB profiles from the VFS-resolved `map/seasons.txt`. The opt-in path applies them once in the scene pass and stops applying the earlier per-material RGB multiplier. Geographic seasonal colormap selection and snow keep their existing timing. The pass calculates map latitude by intersecting the camera projection with the datum plane and interpolates between the installed north, center and south values. The native executable's per-vertex season values, pre-restore buffer encoding, actual bloom contribution and pass scheduling require further runtime evidence. The source probe compiled and linked both installed restore variants in an OpenGL 4.3 core context. The integrated option covers the scene transform without bloom. [Installed shader audit](EU4_SHADER_AUDIT.md).

## Native comparisons

The close-zoom captures use the paused 11 November 1444 Black Sea study and the same stored native shoreline and offshore samples. Mercator used a 1920×1080 viewport at its maximum zoom. The native crops come from a 3440×1440 viewport with a corresponding geographical location. Luma uses displayed RGB. Fine detail is the RMS residual from four neighbors two pixels away.

| View and measure | Native | Default | Levels only | Seasonal restore | Seabed and seasonal restore |
| --- | ---: | ---: | ---: | ---: | ---: |
| Crimean shore mean luma | 95.86 | 90.71 | 105.90 | 101.68 | 98.66 |
| Crimean shore fine detail | 6.12 | 5.51 | 7.25 | 6.49 | 6.50 |
| Offshore mean luma | 65.36 | 67.12 | 74.86 | 74.33 | 68.56 |
| Offshore fine detail | 5.56 | 4.33 | 5.74 | 5.17 | 5.19 |

The isolated restore increases wave contrast and pushes mean luma above the native reference in both regions. The combined path brings the Crimean shore closer while the default remains slightly closer in offshore mean luma.

The 3440×1440 fitted lobby views have landmark residuals of 0.81 pixels RMS in the Caribbean and 1.66 in East Asia. The combined path improves nearshore brightness in both. It also brightens the distant coast bands, where Mercator already exceeded the native reference. This uneven response keeps both effects opt-in.

| Fitted view and water distance from coast | Native | Default | Seabed and seasonal restore |
| --- | ---: | ---: | ---: |
| Caribbean, 3–4 px | 98.96 | 87.85 | 98.54 |
| Caribbean, 31–50 px | 71.77 | 79.81 | 87.17 |
| East Asia, 3–4 px | 116.89 | 93.43 | 105.02 |
| East Asia, 31–50 px | 73.11 | 82.80 | 92.68 |

These captures give a quantitative target for matching the water inputs before scene restore. Preserve the native levels curve while evaluating the color target and the effect of full native water coverage at these locations. [Experimental refraction](WATER_REFRACTION.md).

### Fitted political map

The 11 November 1444 vanilla lobby reference and Mercator captures use the same 3440×1440 framing. The table covers only pixels inside Mercator's painted-land mask with at least 250 of 255 coverage in two predetermined crops. Errors are mean absolute differences in 8-bit RGB components of the final image, including any labels, lines, terrain and shadows within the crop. Coastline landmark registration residuals were 1.66 pixels RMS in East Asia and 0.81 in the Caribbean. The same pixels were compared before and after enabling seasonal scene restore.

| Crop | Painted land pixels | Default mean error | Seasonal restore mean error |
| --- | ---: | ---: | ---: |
| East Asia | 129,286 | 27.930 | 24.871 |
| Caribbean | 1,076 | 26.935 | 22.631 |

The captures hold water refraction off and preserve the political coverage mask. Seasonal restore reduces the painted-land color gap in these views. The remaining error includes color and display differences, and the separate water brightness tradeoff still applies. An equivalent comparison at native terrain mode and across more camera scales is pending. [Atlas level comparison](TERRAIN_RENDERING.md#vanilla-atlas-level-comparison).

## Validation and cost

- All 38 default 1920×1080 comparison frames were byte-identical to checkpoint `e7bc3c6`. Combined options preserved the raw coastline and province raster captures and all 50 CPU/GPU province picks in the two fitted views.
- The new `mercator_gpu_scene_restore` test compares every RGB byte of the levels-only pass to an independent 8-bit reference, with one step of rounding tolerance. It also checks that the seasonal transform changes both real scenes. All 12 targeted engine and SDK tests passed.
- An actual paused renderer run with both options recorded 15 frames at each of five cameras. Consecutive water-only frames changed by at least two RGB levels in 67.9% to 89.5% of the sampled pixels on average. Locations included the mid- and maximum-zoom Pacific, Atlantic, Mediterranean and Lake Superior.
- Six warmed draws per setting on a Radeon RX 9070 GRE measured 0.174–0.205 ms GPU time without restore and 0.232–0.265 ms with seasonal restore at 1920×1080. At 2560×1440 the ranges were 0.282–0.343 ms and 0.372–0.566 ms. The pass adds one color copy, one fullscreen draw and about 7.9 or 14.1 MiB of RGBA8 texture storage at those resolutions. These are fixed-view draw times.

## Reproduce

```powershell
$env:MERCATOR_RESTORE_STUDY = '1'
$env:MERCATOR_PARITY_SIZE = '1920x1080'
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\comparison"
Remove-Item Env:MERCATOR_RESTORE_STUDY,Env:MERCATOR_PARITY_SIZE
```

The study writes default, levels-only and seasonal variants plus `restore.tsv` with timing and draw counts. Repeat with `MERCATOR_WATER_REFRACTION=1` for the joint measurement.
