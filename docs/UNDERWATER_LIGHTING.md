# Depth-dependent underwater lighting

Set `MERCATOR_WATER_REFRACTION=2` to use the depth-dependent ocean donor. Mode 1 retains the first experimental seabed pass for comparison. The capture below combines each donor with the same `MERCATOR_SCENE_RESTORE=1` pass. [Scene restore](SCENE_RESTORE.md).

The installed `gfx/FX/pdxmap.shader` describes an underwater material that transitions from a geographic tint to a repeated terrain tile between world heights 17 and 18.5. It attenuates the macro normal by the cube of relative water height before map lighting and clips above water height plus 3. The new variant applies those equations to the existing refraction target. It derives world height from the filtered height code using the 51-unit normalized-height conversion explicit in the installed lake shader. The sea comparison in the water shader places the nominal coast near code 93.7, and the stock map's scanned land-side median is 95. This supports the scale as a starting point for the submerged material. The engine-supplied native vertex height scale remains unverified.

Mercator resolves the summer geographic tint, macro normal and **underwater_terrain.dds** tile through its existing resource loader. Candidate texture assignments follow the named inputs and existing map asset roles. The native executable's exact sampler assignments remain unknown. The experiment preserves the existing geometry, filtered bathymetry, cached half-resolution target and wave displacement. It uses the province water mask to bound drawing and retains the earlier donor material for lakes. Terrain coverage, shadowing and the native water surface alpha ramp still require separate validation.

## Measured results

The two low-zoom captures use previously fitted 3440×1440 cameras against the local 11 November 1444 lobby. Each mean uses the same discrete water mask and screen-space coastal distance. The close-zoom Black Sea captures use the paused native reference and corresponding Mercator coast and open-water patches.

| Region | Native mean luma | Default | Mode 1 and restore | Mode 2 and restore |
| --- | ---: | ---: | ---: | ---: |
| Caribbean, 3–4 px from coast | 98.96 | 87.85 | 98.54 | 97.03 |
| Caribbean, 31–50 px | 71.77 | 79.81 | 87.17 | 82.30 |
| East Asia, 3–4 px | 116.89 | 93.43 | 105.02 | 104.91 |
| East Asia, 31–50 px | 73.11 | 82.80 | 92.68 | 86.70 |
| Crimea at maximum zoom, nearshore | 95.86 | 90.71 | 98.66 | 98.61 |
| Black Sea at maximum zoom, offshore | 65.36 | 67.12 | 68.56 | 65.26 |

The donor by itself fell from 55.37 to 46.13 luma in the outer Caribbean band and from 61.10 to 49.68 in East Asia. The combined path preserves most of the added nearshore brightness and reduces the earlier offshore overshoot. The default is still closer in both outer wide-view bands and the native coastal color contrast is steeper. The close Black Sea offshore fine detail measured 5.18 levels of high-pass RMS against native 5.56. Similar mean luma in that patch establishes a luminance result for one view. Water hue, exact depth mapping, and regional appearance still need work.

Applying the installed sea opacity equation to the aligned raw height codes predicts full coverage in all 4,792 Caribbean and 9,642 East Asia samples in the 31–50 px bands. Even the 3–4 px band had only one raw height code in the transition. This nearest-texel diagnostic omits native filtering and establishes where to look next. Away from the immediate edge, the fixed palette color still contributes to Mercator's wide-view blend while the documented opacity curve gives the original material full coverage.

## Verification and performance

- The 38 default capture files are byte-identical to the preceding checkpoint. In both fitted views the raw coast and province rasters and the 50 CPU/GPU province picking records are identical.
- The new GPU regression exercises lit underwater data, confirms that the rendered water changes with mode 2, and verifies stationary caching and a camera-triggered refresh. The target was reused across all six stationary timed draws and rebuilt for all six moving draws.
- In a separate running preview with both options enabled, all five fixed cameras recorded 15 paused-calendar frames. The mean share of water pixels changing by at least two RGB levels per transition was 77.9% at mid Pacific zoom, 89.3% at maximum Pacific zoom, 78.6% in the Atlantic, 69.6% in the Mediterranean and 84.7% on Lake Superior.
- The warmed 1920×1080 study measured 0.303 ms for the stationary source-variant GPU draw, including scene restore, and 0.319 ms during camera changes. This is the isolated world draw on the Radeon RX 9070 GRE. The stock experimental donor measured 0.305 and 0.525 ms in a separate sample. Comparable no-refraction controls varied from 0.286 to 0.443 ms, so the measurements do not establish a speedup.

For the fitted study, set `MERCATOR_SURFACE_PROBES=1`, provide the capture's landmarks via `MERCATOR_REFERENCE_POINTS`, and run `--eu4-map-parity`. The probe exposes the undisplaced donor in `water-refraction.bmp`. See [native reference capture](NATIVE_REFERENCE_COMPARISONS.md) and [GPU refraction controls](WATER_REFRACTION.md).

The later [height-driven sea coverage](SEA_COVERAGE.md) checkpoint measures the next change to the same experimental path. The table above records the original fixed-blend results.
