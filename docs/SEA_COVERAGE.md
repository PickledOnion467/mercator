# Height-driven sea coverage

The sea effect in the locally installed `gfx/FX/pdxwater.shader` defines a narrow opacity ramp from a filtered height sample around code 93.7. It blends the rendered surface over the scene below it. Mercator now uses that curve in the experimental water path selected by `MERCATOR_WATER_REFRACTION=2`, replacing the fixed palette blend for sea pixels. It uploads the resolved heightmap at 5632×2048 as normalized R8 in vanilla, preserving the original height codes at mip level zero. Linear sampling and generated mipmaps supply height values at the raster footprint. The existing lower-resolution bathymetry still drives the bed lighting and wave displacement.

The opacity is (1 - mathrm{clamp}(50 	imes (h/93.7 - 0.995), 0, 1)) for height code (h). Fully covered sea uses the animated water material. At the narrow transition the surface composites over the stationary, undisplaced seabed render. Where the seabed target has no coverage, the installed geographic water colormap fills the underlying sample. This is Mercator's fallback for missing scene color. The native renderer supplies a separate underlying scene and can include terrain, shadows and other content.

The province raster and curved coastal mask still control the visible geographic boundary and picking. The sea path excludes lakes, which have a separate effect in the installed shader. An explicit `MERCATOR_WATER_SHADE` override continues to use the existing adjustable blend.

## Fitted comparison

The following display-luma means use the same pixels in the 3440×1440 11 November 1444 coastal views. Both experimental columns include the depth-lit seabed and seasonal scene restore. The reference is the local native EU4 capture.

| View and band | Native | Default | Prior experimental blend | Height-driven coverage |
| --- | ---: | ---: | ---: | ---: |
| Caribbean, 3–4 px | 98.96 | 87.85 | 97.03 | 99.56 |
| Caribbean, 31–50 px | 71.77 | 79.81 | 82.30 | 79.00 |
| East Asia, 3–4 px | 116.89 | 93.43 | 104.91 | 110.47 |
| East Asia, 31–50 px | 73.11 | 82.80 | 86.70 | 84.88 |

The sea-opacity GPU readback found partial opacity in 1 of 2,054 Caribbean and 13 of 2,904 East Asian pixels at 1–2 pixels from the coastline. An additional East Asian pixel was partially transparent at 5–8 pixels. All 14,434 outer-band samples were fully covered. The comparison therefore primarily tests removal of the constant sea palette in broad water. At maximum zoom the fixed Crimean shore and Black Sea offshore patches retained mean luma of 98.61 and 65.26 respectively.

Native water remains bluer in the fitted views. The mean outer-band red component was 71.7 versus native 58.4 in the Caribbean, and 75.3 versus native 56.7 in East Asia. Some intermediate East Asian bands were brighter with the new blend than with the prior experiment. The material stays opt-in while the remaining surface and donor color inputs are investigated.

## Verification and cost

- All 12 targeted vanilla and SDK tests passed. The GPU fixture verifies opacity bytes 255, 150, 14 and 0 for height codes 93–96. The installed regression confirms a fully covered Atlantic sample, a changed water surface and the existing cached seabed behavior.
- All 38 default 1920×1080 images matched checkpoint `beba2ef` byte for byte. The fitted captures preserved both raw height and coastline masks, the raw province raster and the 50 CPU/GPU province picking records.
- A real paused preview with both options enabled recorded 15 frames at each of five cameras. On average between successive frames, 77.8–89.4% of pixels changed by at least two RGB levels across the Pacific, Atlantic, Mediterranean and Lake Superior water samples.
- The full-resolution R8 mip chain adds approximately 14.7 MiB of GPU texture data for vanilla only when the option is active. At 1920×1080, six stationary world draws on the Radeon RX 9070 GRE averaged 0.327 ms with the prior blend and 0.355 ms with height coverage, including scene restore. Separate moving trials measured 0.344 and 0.486 ms respectively. The moving controls varied by about 0.12 ms even when refraction was disabled, so those timings do not isolate a movement cost.

With `MERCATOR_SURFACE_PROBES=1`, the parity capture writes `sea-opacity.bmp` and reports the full-height sampler in `texture-bindings.tsv`. The opacity diagnostic uses the same sampled height and equation as the renderer. Set `MERCATOR_REFERENCE_POINTS` for the fitted coastlines. [Depth-dependent seabed lighting](UNDERWATER_LIGHTING.md), [Scene restore](SCENE_RESTORE.md), [Native references](NATIVE_REFERENCE_COMPARISONS.md).
