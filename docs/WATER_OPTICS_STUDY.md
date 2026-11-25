# Wide-view water optics

The fitted comparison runs Mercator at the 3440×1440 native lobby resolution and 11 November 1444 scenario date. Landmarks have RMS residuals of 0.81 pixels in the Caribbean and 1.66 in East Asia. Frame buffers share the same fixed camera, wave phase, bed lighting, height-driven coverage and scene restore. Each diagnostic changes one surface term or one documented group of terms. Raw height, coast, province and 50 picking records matched the preceding checkpoint.

The desktop `gfx/FX/pdxwater.shader` gives the sea and lake the same high-exponent specular law. Its exponent is 0.9 times map width and its gain is 3, with the output limited to 1. The source Fresnel has a base weight of 0.25 and a tenth-power incidence term. The installed shader has no separate low-amplitude wave diffuse multiplier. Its common fog uses distance and angle with constants from `gfx/FX/constants.fxh`. The exact native camera position, optical field of view and textures provided by the engine remain unverified.

The projection-linked diagnostic constructs a top-down optical eye from Mercator's calibrated field of view and the fitted overhead scale. It changes the eye vector used for lighting and leaves the geometric projection and picking fixed. The test establishes the visual effect of this host hypothesis. It cannot establish the native optical eye or its cubemap transform.

## Measurements

Outer-band means use 31–50 pixels of water distance from the coast. The last two columns measure mean absolute RGB differences per pixel and channel against the native still. Smaller errors indicate closer color in the measured band.

| Diagnostic | Caribbean luma | East Asia luma | Caribbean RGB error | East Asia RGB error |
| --- | ---: | ---: | ---: | ---: |
| Native EU4 | 71.77 | 73.11 | — | — |
| Prior experimental water | 79.00 | 84.88 | 11.08 | 15.52 |
| Cubemap omitted | 42.72 | 49.86 | 30.09 | 24.77 |
| Geographic water color as the full refraction term | 70.12 | 79.70 | 9.37 | 13.28 |
| Source specular | 78.04 | 83.91 | 10.75 | 15.07 |
| Source Fresnel | 80.64 | 86.47 | 11.81 | 16.40 |
| Source Fresnel and specular without preview wave diffuse | 82.81 | 88.81 | 12.84 | 17.80 |
| Projection-linked eye | 77.76 | 93.69 | 10.53 | 21.40 |
| Source lighting, projection-linked eye and distance fog | 84.96 | 99.06 | 14.37 | 26.16 |

The cubemap contributes substantially to water brightness, and omitting it misses the native sample on the dark side. The projection-linked eye improves the Caribbean offshore sample slightly and brightens East Asia by 8.80 luma. The installed distance fog further brightens the latter with that eye. This isolates a host input problem and rules out adopting a virtual-eye approximation for these views.

Substituting only the geographic water colormap improves offshore color in both crops, especially excess red. It also darkens the 3–4 px nearshore bands from 99.56 to 90.21 in the Caribbean and from 110.47 to 102.36 in East Asia. The native nearshore means were 98.96 and 116.89. The test points to missing color and depth behavior in the water layer inputs. Replacing the bed with the colormap across the entire map loses the measured coastal improvement.

The source specular reduces the earlier broad highlight by approximately one luma level over both crops. It has a small effect compared with the refraction and cubemap inputs. The shader study tracks source Fresnel, lighting and the optical-eye hypothesis separately.

## Reproduce

Set `MERCATOR_WATER_STUDY=1` and `MERCATOR_REFERENCE_POINTS` together to capture the material ablations at the fitted reference. Set `MERCATOR_WATER_REFRACTION=2` and `MERCATOR_SCENE_RESTORE=1` for the comparison above. `fitted-water-study.tsv` records the full-frame timings and the inferred optical eye heights. The regression verifies that the repeated baseline matches the ordinary fitted capture and that the ablations reach the framebuffer.

The study produced byte-identical imagery between its own baseline, the ordinary fitted political capture and the raw probe scene. Compared with the preceding uninstrumented binary, only 40 Caribbean and 26 East Asian color bytes differed in 14,860,800-byte framebuffers, by at most two steps. The separately rendered 38 normal 1920×1080 frames matched byte for byte.

[Height-driven sea coverage](SEA_COVERAGE.md), [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

## Integrated highlight

The experimental depth-lit path now uses the source specular exponent and gain when its screen-space refraction target is available. This applies to the sea and lake material, whose installed effects share that equation. The specular probe reads the same function as the material. The fitted study retains the earlier highlight as the `legacy-specular` capture. The measurements above were taken before the change, so the subsequent integrated baseline should be compared to the source specular row.

The uninstrumented experimental renderer matched the source-specular diagnostic at both fitted cameras. Differences were confined to 30 and 35 bytes in the Caribbean and East Asia RGB buffers, by at most two code values. All 38 normal reference frames matched byte for byte. The inherited diffuse, Fresnel, fog, and camera behavior are still part of the compatibility study. The measured offshore color deficit points mainly to refraction and sky inputs.

At 3440×1440 the paired East Asia political world draw measured 1.569 ms before and 1.565 ms after, averaging six warmed GPU draws. The Caribbean trial ranged from 2.299 to 1.601 ms across the pair. The sample does not establish a performance change. The implementation adds no textures or render passes.

All 12 targeted vanilla tests passed. The paused renderer recorded 15 frames at each of five water cameras with the source highlight active.

## Underwater geographic tint binding

The installed underwater effect declares a geographic tint input. Its host binding remains unverified. A paired run substituted `colormap_water.dds` for `colormap_summer.dds` only inside Mercator's depth-lit ocean donor. Both 3440×1440 cameras, the wave phase, the coverage mask, the refraction geometry and the surface terms were fixed. The scene and raw donor buffers were captured before the substitution, after it and again after restoring the original texture choice. The repeated baselines matched byte for byte.

| Fitted view and coast distance | Native luma | Summer tint luma | Water tint luma | Mean absolute RGB error, summer and water |
| --- | ---: | ---: | ---: | ---: |
| Caribbean, 3–4 px | 98.96 | 98.62 | 79.99 | 12.56 / 22.39 |
| Caribbean, 31–50 px | 71.77 | 78.04 | 57.14 | 10.75 / 18.05 |
| East Asia, 3–4 px | 116.89 | 109.52 | 95.70 | 17.95 / 24.61 |
| East Asia, 31–50 px | 73.11 | 83.91 | 64.71 | 15.07 / 15.78 |

The water colormap reduced nearshore brightness by 14–19 levels and increased mean absolute RGB error in all ten measured bands. The summer tint remains the active candidate. The result applies to these scenes and the current reconstructed pass. The native sampler assignment still requires host evidence. This test changes the input to the **underwater pass**. The `geographic-water-only` capture above substitutes the complete refraction contribution at the **surface pass**.

The overview border change exposed a fixed-camera repeatability issue in the experimental refraction path. Seven pixels differed in a reproduced 960×402 frame. Each was within two pixels of a coast, and the raw underwater donor matched. The experimental shader now samples the reflection cubemap before the per-pixel land and water branch, so mip selection has valid derivatives across mixed shoreline quads. The existing byte-for-byte comparison passed three consecutive runs after this change.

To capture the comparison, also set `MERCATOR_SURFACE_PROBES=1` alongside the fitted-water settings above. The `water-colormap-bed` variant records the composed frame and its raw donor. `baseline-repeat` verifies that both images return to the original binding and state. All 38 default parity captures were byte-identical to the prior revision. The 12 vanilla engine, GPU and SDK tests passed. The 1920×1080 default run initialized in 2.16 s with a 242.4 MiB peak working set on the local system.
