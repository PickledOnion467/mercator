# Country label rendering

Mercator uses 11 November 1444 ownership, the original province bitmap and the loaded country names. Press `N` to toggle names. Country selection changes fit priority. The same ownership and collision tests apply to the selected country.

## Installed font

`gfx/fonts/Mapfont.fnt` is a single-page BMFont text descriptor for bold Trajan Pro. The inspected installation has a 100-unit line height, 78-unit baseline, 218 glyph records and 3,789 kerning pairs. `Mapfont.dds` is a 1024×1024 32-bit atlas with 11 authored mip levels. Its alpha channel encodes antialiased glyph coverage, including the subtle baked outline. The stock shader in `gfx/FX/mapname.shader` samples the atlas and applies distance fog. Mercator blends the installed atlas color and alpha through its own GLSL program.

The loader applies atlas advances, kerning, and fixed additional tracking to uppercase localized names. Alpha readback at initialization trims transparent padding from glyph bounds while preserving the advance. The original atlas covers ANSI characters. Missing characters use the question glyph. If the descriptor or atlas fails to load, a Windows font generates a fallback atlas for straight labels.

## Geography and fit

- `src/extension/eu4_preview_import.hpp` prepares a compact ownership lookup from the SDK. Original raster IDs are still available at this stage. Owned passable land supplies placement input.
- `src/extension/world_preview_label_paths.hpp` downsamples the ownership raster with center and corner probes. Four-connected components wrap horizontally. A distance field measures clearance from coasts, impassable land and neighboring countries. Up to three candidate components per country are ranked by area with a bonus for a capital component.
- Within each candidate, the covariance principal axis locates opposite interior ends. A clearance-weighted A* search produces a route within the component. Corner cutting is excluded. A smoothed route is resampled by distance into a flat point array, with at most 32 points per path.
- `src/extension/world_preview_labels_win.hpp` projects each route through the active camera, fits a bounded text size to its screen length, and places each glyph along the local tangent. It also tries straight placements at interior anchors. Each glyph tests a three-by-three grid using the terrain-aware picking routine. The tests exclude water, impassable land, and other countries. Overlap testing rejects nearby glyph quadrilaterals after a bounding rectangle filter.
- Label eligibility uses the estimated screen area of each connected land component and the minimum size of the actual font glyphs. Province count no longer gates entry. The area estimate applies when projection scale is uniform. At tilted views, visibility and territorial glyph checks determine the fit. Ownership queries reuse repeated screen samples within one layout. A camera change rebuilds the samples.
- Submission uses one instanced draw. The instance buffer is regenerated when the camera, viewport, DPI, terrain displacement, projection mode or selected country changes. The import retains compact path and point arrays. Component search buffers are temporary.

## Verification and open differences

A qualitative inspection of the installed 1444 political lobby showed black lettering with a soft outline, a wide range of sizes, visibly curved Scandinavian and steppe labels, and rotated lettering in Iberia. Some countries were repeated across separated territory. The native zoom and view were approximate. Mercator retains one label per country and may suppress a word where no tested fit is large enough. The raster probes sample each glyph rectangle. Small unsampled land or water features can fall within it.

The synthetic fixture covers a bent component, disconnected island, seam-wrapped component and deterministic rebuilding. The installed test checks visible ink in the France framebuffer, stationary-camera buffer reuse, and country containment and collision across representative tags. The capture script records accepted bounds in `labels.tsv` for visual review. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).

The 3440×1440 native lobby comparison uses two registered overview cameras for the 11 November 1444 bookmark. The previous 22-province threshold hid Mongolia, Korchin and Solon in the East Asia view. They have 21, 11 and 7 owned provinces in the snapshot. Each appears in the revised capture using the installed font. The test also verifies unselected Solon at zoom 1.45. Terrain frames and all 50 pick records matched the previous render. The country set is much fuller, while individual angles, sizes, the native fade and detached-territory repetition still differ.

| Camera | Previous labels | Revised labels | Revised layout without sample reuse (ms) | Revised layout with sample reuse (ms) | Previous GPU draw (ms) | Revised GPU draw (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Caribbean | 13 | 66 | 6.065 | 4.116 | 1.603 | 1.622 |
| East Asia | 13 | 69 | 5.784 | 4.571 | 1.581 | 1.614 |

Layout timings measure one rebuild. Across 14 ordinary 1920×1080 cameras with names enabled the median was 0.597 ms before and 1.416 ms after. Stationary draws reuse the generated label buffer. GPU timings average six warmed draws on a Radeon RX 9070 GRE. Fitted captures write `reference-labels.tsv` with tags, owned province counts, turns and pixel bounds.

Future ownership changes will require rebuilding affected label routes and invalidating the cached layout. Native label repetition, exact zoom fades, variable tracking and additional writing systems remain open. The layout uses independently implemented geometry and the locally installed font inputs.
