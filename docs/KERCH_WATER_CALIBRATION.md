# Kerch camera and water clock calibration

The 11 November 1444 footage records vanilla EU4 at maximum zoom with a fixed camera and paused calendar. The frame size is 3440×1440. `tools/eu4_kerch_camera.tsv` records a north-aligned camera calibrated against five shore panels around Cafa, Matrega and the Sea of Azov. At confident screenshot pixels, blue-dominant samples designate water and red- or green-dominant samples designate land. The corresponding reference mask comes from Sea of Azov and Eastern Black Sea province RGBs in the installed map. UI, the unrelated dialog visible in the original desktop capture, and the Adyghe comparison panel were outside the fitting samples. Native JPEG compression, overlays near ports and smoothing along raster edges remain sources of uncertainty.

For a screen offset `(sx, sy)` in pixels from the viewport center, the inverse projection on the sea plane is `(center_x + a*sx/(1+k*sy), center_y + b*sy/(1+k*sy))`. The saved row supplies `a`, `b` and `k` as well as the map center and exact viewport size. Its effective pitch is 44.9° from overhead, vertical lens 42.95°, and eye height 32.1 map units above the plane. These are local fitted parameters. The ordinary interactive camera has its own lens, tilt and elevation model.

On three points in the native time sequence, the mean class-balanced mismatch across the fitting panels was 6.0–6.8%, compared with 11.6–12.5% for the best retargeted ordinary maximum-zoom camera. In the Adyghe holdout, the registered camera reached 2.7–2.9% mismatch, similar to the retargeted ordinary camera. The registered camera uses the same Mercator clip transform, viewport, terrain mesh and eye-direction path as the interactive renderer. The synthetic regression checks plane-to-screen round trips and rejects dimension, horizon and column-count mismatches.

The five fitting rectangles in native screen pixels were `(60,487)–(950,705)`, `(205,363)–(1050,473)`, `(1015,479)–(1500,635)`, `(1300,281)–(1650,470)` and `(70,175)–(625,350)`. The Adyghe holdout was `(2040,950)–(3000,1410)`. The fit sampled each panel at nine-pixel intervals, ignored pixels with all channels below 37, and used a sea threshold of `B−R≥9` and `B−G≥7`. The land threshold was `max(R,G)−B>5`. It minimized the mean mismatch against bilinear water coverage, weighting sea and land equally within each panel. Frames 0, 7 and 14 served as the reported validation samples. Only frame 0 informed the fit.

## Wave motion

The native sample interval was 233.5 ms, and the Mercator study used 234 ms. Three open-water patches use the same screen crops for both sequences. Normalized correlation of adjacent high-pass luma frames measures the two counter-moving contributions. The projected source vectors below use the installed per-unit rates, sampled at the center of each registered crop. Values are screen pixels in image orientation. The predicted values assume one source clock unit per second and a normalized map with one horizontal wrap.

| Sample | Native west / east peaks | Source projection at one unit per second | Mercator legacy | Mercator one unit per second |
| --- | --- | --- | --- | --- |
| Central | (−3, −3) / (+6, 0) | (−3.10, −3.06) / (+6.04, +0.50) | (−14, −14) / (+28, +2) | (−2, −3) / (+6, +1) |
| West | (−2, −3) / (+6, 0) | (−2.33, −2.90) / (+5.77, +0.48) | (−10, −14) / (+27, +2) | (−2, −3) / (+6, 0) |
| East | (−4, −3) / (+7, +1) | (−4.14, −3.33) / (+6.45, +0.55) | (−18, −16) / (+31, +2) | west ambiguous / (+7, 0) |

The one-unit rate explains the measured motion and both directions from the installed functions. The earlier unregistered comparison gave a larger rate estimate because the Mercator pixel footprint differed. Vanilla now uses one source clock unit per second and the source-derived phase velocities. Visual seconds remain monotonic and independent of the paused historical calendar. This changes ocean and lake motion. The river and visibility clocks remain in wall seconds.

The matched view exposes a separate contrast gap. Native central water produced 5.62 luma levels of fine-detail RMS, and Mercator produced 2.31 at the matched clock. In a fixed-phase capture of the experimental refraction and scene restore combination, omitting the reflected cubemap reduced this patch from 2.51 to 0.49 RMS. Omitting either moving wave layer on its own yielded 3.05–3.16 RMS. Removing the broad specular term produced no measurable change in that patch. Lake-specific material composition, the native reflected texture and the exact lighting, shadow and distance-fog contract remain open.

## Reproduce

Set `MERCATOR_WAVE_REFERENCE_CAMERA` to `tools/eu4_kerch_camera.tsv`, `MERCATOR_WAVE_CLOCK_STUDY=1` and `MERCATOR_PARITY_SIZE=3440x1440` for `--eu4-map-parity ASSETS EU4_ROOT OUTPUT`. The `registered` output folder contains fixed-camera sequences for the prior rate, the vanilla rate and the intermediate rate. `water-study.tsv` records the timing in shader clock units per second. `MERCATOR_WATER_STUDY=1` can use the same registered camera for material contribution stills. [Installed shader readback](WATER_WAVE_TIMING.md).

The updated standalone readback agreed with the installed sea and lake wave functions at clock ratio 1 over all 12,288 matched samples. Maximum component error was `1.8e-7`. All eight vanilla GPU tests and five data tests passed. The live GPU test reads back the active clock rate and checks continued framebuffer changes with the calendar paused. All 38 zero-phase 1920×1080 captures matched the preceding checkpoint byte for byte.

On the Radeon RX 9070 GRE, median synchronized GPU time for the 3440×1440 matched draws was 0.467 ms at the legacy rate and 0.474 ms at the vanilla rate. The 1080p comparison run imported the world in 1.65 s, reached a ready preview in 2.43 s, and recorded a 322.6 MiB peak process working set. The user-facing preview was open during these measurements.

The subsequent same-camera comparison measures the loss of surface contrast from automatic cubemap mip selection and tests the installed 4× anisotropy setting. [Close-water reflection filtering](WATER_REFLECTION_FILTERING.md).
