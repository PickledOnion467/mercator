# Native EU4 reference comparisons

The fitted capture path uses measured map landmarks to choose a Mercator camera. It leaves the interactive camera and ordinary parity presets unchanged. Matching the image positions of several landmarks makes it easier to separate material differences from camera placement.

## Reproduce the captures

Use the source map coordinates from the original province raster, with the top-left pixel as the origin. Enter corresponding screen coordinates from a native screenshot of the same dimensions, also measured from the top left. A view needs at least three distinct, noncollinear landmarks. Prefer points spread across the comparison crop. The included sample uses island centroids. Province or city anchor points also work when both images identify the same location.

```powershell
$env:MERCATOR_PARITY_SIZE = '3440x1440'
$env:MERCATOR_REFERENCE_POINTS = (Resolve-Path .\tools\eu4_reference_landmarks.tsv).Path
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\reference-captures"
Remove-Item Env:MERCATOR_REFERENCE_POINTS
```

The TSV header is `view`, `landmark`, `map_x`, `map_y`, `screen_x`, `screen_y`, separated by tabs. Blank lines and lines beginning with `#` are allowed after the header. The fitter tries the existing overhead and perspective projections, derives the camera center from the landmark rays at each zoom, and chooses the minimum measured screen error. The per-landmark file retains the original and fitted coordinates. The camera file records RMS and maximum errors, the Mercator camera center and scale, terrain pitch, resolution, scenario, and CPU and GPU timing. Identical camera settings are used for the paired Mercator political and terrain frames. The fitter evaluates both projections regardless of the ordinary overhead switch.

## Captured comparisons

The native political source is the live 11 November 1444 vanilla lobby at 3440×1440. The local launcher configuration listed no enabled mods and no disabled DLC. The local settings file enabled terrain, water, shadows, reflections, rivers, trees and ambient objects with 8× multisampling. Its high-resolution terrain option was disabled. These are saved settings. Mercator ran the same world date and image dimensions. Its framebuffer and interface differ from the native lobby. An unrelated Windows error dialog covered the center of the native desktop, so the Caribbean and East Asia crops were taken from unobscured regions.

The Mediterranean reference is an existing 3440×1440 native main-menu screenshot. Its scenario date and graphics state are unavailable. This is a second geometric scale and a terrain reference, with higher alignment error than the live lobby views.

| Native reference | Landmarks | Mercator zoom | RMS | Max |
| --- | ---: | ---: | ---: | ---: |
| Caribbean political lobby | 4 | 0.844 | 0.81 px | 1.22 px |
| East Asia political lobby | 3 | 0.838 | 1.66 px | 1.96 px |
| Both lobby regions in one fit | 7 | 0.834 | 4.72 px | 6.04 px |
| Mediterranean main-menu terrain | 5 | 3.176 | 30.40 px | 47.88 px |
| FRA start camera (live game, 2026-12-13) | 5 | 8.336 | 8.39 px | 12.38 px |

The source island centroids use a downsampled land and water mask from the province raster and map classification lists. The screen centroids use the corresponding visible land components from each local capture. Color thresholds, coastline rendering and output compression can shift a centroid. The recorded errors describe the input landmarks. Independent holdouts and matched regional zoom series remain open.

- In the Caribbean, the island shapes align closely. Native shallow-water highlights spread into more of the surrounding sea, with visible surface texture and sea-zone lines at this zoom. Mercator water looks smoother and its island outlines are darker.
- In East Asia, the native lobby has brighter shallow water east of China and around Japan. Its small province outlines read thinner. Mercator's Ming label follows a shorter, more diagonal path. The fitted coast establishes a comparable framing for these differences.
- In the Mediterranean, the broad relief and foliage bands are recognizable across renders. The measured offsets increase toward Crete and Cyprus. Apparent differences in surface detail, snow, vegetation and water remain qualitative at this camera. The main-menu capture needs a better camera and scene match.

The synthetic CTest generates known overhead and perspective views with relief across the horizontal seam and verifies that the fitter recovers both. It also rejects malformed and unsafe landmark data. The installed-game capture path rejects out-of-bounds coordinates with a source line number. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).

## Start camera

The FRA start view (`start-fra` in the landmark file) fits a perspective camera centred at map (2839, 559), 5 texels from Paris's city position (2842, 554), at zoom 8.336 with an eye height of 442. eu4.exe centres the start on the capital (FUN_141475db0 calls FUN_14139c6a0, which places it at ((width + panel) / 2, height / 2)) and keeps the camera's normalised zoom z, where height = ground + z^2 (max - ground) (FUN_14109db50, FUN_14109d830). The lobby's country selection caps z at an NGui focus define (FUN_1411c76f0). Update 2026-12-13: the start height is now traced. FUN_14081af10 sends the camera (FUN_14109d140) to the player's capital at height DAT_141dc1904 = 310, its eye camera_tilt x 0.3 = 30 map units south of the capital (camera_tilt defaults to 100 in FUN_140ad2380; the captures' settings also have 100), and the camera is EU4's perspective camera with a 0.785 rad vertical field of view, near 5, far 4000 (FUN_14109b830 -> FUN_141581880). Mercator's EU4 interface now draws through that camera (preview_camera::eu4) and starts at height 310, replacing the fitted zoom 8.336; the fitted eye height 442 at Mercator's old 30-degree field of view covers about the same ground as 286 at 45 degrees, close to the traced 310. The camera's target is at height 0 and the sea surface (Mercator's map plane) at 19 (gfx/FX/pdxmap.fxh WATER_HEIGHT, also the zoom target height in FUN_14109ec30). With those traced values and nothing fitted, the five start-fra landmarks project with RMS 6.3 px (target 2840, 557, 3 texels from Paris's city), better than the old fitted camera's 8.39 px; a blend of the new render with mm_2_political overlaps coasts and province names.

