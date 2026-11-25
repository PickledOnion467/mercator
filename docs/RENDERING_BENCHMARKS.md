# Rendering benchmarks

## Setup

Release x64, MSVC and the Visual Studio 18 2026 generator, AMD Radeon RX 9070 GRE, OpenGL 4.6 compatibility profile, driver 26.11.2.261114. All runs use the pinned SDK and stock EU4 v1.37.5.0, 11 November 1444, a hidden 1100×590 map viewport and identical camera anchors. The baseline is capture harness `cdafed9`, before relief and material changes. The final values are medians of three launches. The baseline has one launch. Each reported view averages six warmed-up frames per launch.

CPU submission measures time inside the map draw call. GPU time uses an OpenGL elapsed query around the map draw, including the clear. The query result is collected outside the CPU interval. Draw counts measure OpenGL API submissions. One multi-draw indirect call counts as one submission even if it contains many tile commands. Presentation, input, swap/video pacing, actual interactive frame timings and dedicated GPU memory were outside this test. Peak working set is Windows process RAM, including textures and models first touched during captures.

| Initialization and memory | Baseline | Final median |
| --- | ---: | ---: |
| Import, ms | 1,561.37 | 1,557.10 |
| Time until ready, ms | 1,941.92 | 2,052.37 |
| Peak process RAM | 211.2 MiB | 267.3 MiB |

## Selected camera measurements

| View | Mode | CPU baseline / final, ms | GPU baseline / final, ms | Final draw calls |
| --- | --- | ---: | ---: | ---: |
| Europe, maximum | Political | 0.073 / 0.137 | 0.076 / 0.064 | 10 |
| Europe, maximum | Terrain | 0.152 / 0.363 | 0.250 / 0.145 | 13 |
| Europe, intermediate | Political | 0.026 / 0.170 | 0.127 / 0.151 | 8 |
| Europe, intermediate | Terrain | 0.027 / 0.037 | 0.131 / 0.163 | 7 |
| Europe, continental | Political | 0.026 / 0.079 | 0.198 / 0.230 | 7 |
| Europe, continental | Terrain | 0.023 / 0.033 | 0.202 / 0.230 | 6 |
| Alps | Political | 0.055 / 0.118 | 0.140 / 0.069 | 12 |
| Alps | Terrain | 0.125 / 0.333 | 0.112 / 0.136 | 16 |
| Scandinavia | Terrain | 0.029 / 0.028 | 0.094 / 0.114 | 7 |
| Pacific Ocean | Terrain | 0.026 / 0.023 | 0.165 / 0.182 | 12 |
| International date line | Terrain | 0.038 / 0.092 | 0.051 / 0.060 | 6 |

All 36 camera and mode rows are present in the capture manifests. The baseline manifest predates draw counts. Relief and materials raised startup time and working-set usage. The close-up terrain CPU cost and political label-layout cost increased. GPU timings varied by view. Six frames are useful for comparing passes under the same setup and can show scheduling noise.

## Alpine scenery toggle

Same terrain view at zoom 28. With the first terrain frame groups excluded, medians across the final three launches were:

| Scene content | CPU submit, ms | GPU time, ms | Draw calls |
| --- | ---: | ---: | ---: |
| Site decorations and vegetation | 0.316 | 0.150 | 16 |
| Site decorations only | 0.116 | 0.085 | 12 |
| Base map, boundaries and rivers | 0.024 | 0.066 | 7 |

The earlier build sampled height for every candidate object; its single run measured 0.576 ms CPU for this same full scene. The final build culls candidates outside the horizontal viewport before height sampling. All 36 final framebuffers had identical checksums to the build immediately before that optimization. The base mesh also skips wrapped copies outside the viewport, while boundaries retain the existing tile culling and indirect batches. Model and glyph instances reuse buffers and texture handles.

## Live water increment

One paired 1100×590 comparison with the `55f62d7` capture and the new material kept the cameras and draw counts fixed. The old and new hidden parity tests reached a first usable view in 2,033 and 2,091 ms. Peak working set was 267.7 and 268.0 MiB. The cubemap stores roughly 4.0 MiB of original compressed data. Dedicated VRAM usage was outside this measurement.

| View | GPU time before / after, ms | Draw calls |
| --- | ---: | ---: |
| Pacific political | 0.246 / 0.247 | 13 |
| Pacific terrain | 0.183 / 0.250 | 12 |
| British Isles terrain | 0.116 / 0.142 | 8 |
| Japan terrain | 0.084 / 0.116 | 8 |

This is an isolated six-frame GPU draw comparison from one paired launch. Driver scheduling and cold resource effects remain possible. [The paused runtime capture](WATER_ANIMATION_VALIDATION.md) has separate presentation-call and framebuffer motion evidence.

## Installed terrain material benchmarks

Release MSVC build on the AMD Radeon RX 9070 GRE. Each row reports the median of the six-frame means for 18 fixed cameras per mode. The default window and each offscreen resolution were measured in a single launch. The views retain their center and zoom; aspect-ratio changes expose different horizontal regions.

| Capture | Political GPU, ms | Terrain GPU, ms | Import, ms | Ready, ms | Peak system working set, MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1100×590 previous materials | 0.122 | 0.139 | 1540 | 2039 | 267.8 |
| 1100×590 installed material blend | 0.123 | 0.167 | 1554 | 2061 | 268.7 |
| 1920×1080 offscreen | 0.211 | 0.299 | 1695 | 2214 | 269.3 |
| 2560×1440 offscreen | 0.306 | 0.493 | 1586 | 2102 | 269.4 |
| 3440×1440 offscreen | 0.401 | 0.587 | 1576 | 2082 | 269.7 |

GPU timings cover the isolated scene draw and exclude capture readback and window presentation. Ready times precede offscreen framebuffer allocation. The working set is process CPU memory; GPU memory and desktop presentation pacing are still unmeasured. Per-camera results are recorded by the capture command. [Reproduction instructions](VISUAL_REGRESSION_TESTS.md).

## Political terrain material and occupation

Release MSVC on AMD Radeon RX 9070 GRE. Each value is the median of six-frame means from the same 18 historical camera targets. Each row is one offscreen launch. Terrain-mode timings are included as a control.

| Capture | Political CPU submit, ms | Political GPU, ms | Terrain GPU, ms | Import, ms | Ready, ms | Peak process working set, MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Previous 1080p | 0.124 | 0.205 | 0.298 | 1556 | 2073 | 269.8 |
| Political material 1080p | 0.115 | 0.281 | 0.315 | 1574 | 2081 | 269.4 |
| Political material 1440p | 0.130 | 0.473 | 0.450 | 1575 | 2078 | 269.4 |

The political draw count ranged from six to thirteen at each resolution and before the change. The timings exclude capture readback, synchronization for presentation and desktop composition. These single-launch results include run-to-run GPU variability.

## Close contours and border materials

Release MSVC on AMD Radeon RX 9070 GRE. Each resolution compares the 18 common historical cameras at commit `3b08a20` with the curved contours and installed ribbon textures. Values are medians of six-frame means. The maximum-zoom European row is reported separately to expose the close-path cost.

| Resolution | Political GPU before / after, ms | Terrain GPU before / after, ms | Europe maximum political GPU, ms | Europe maximum political draws | Ready before / after, ms | Peak working set before / after, MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920×1080 | 0.281 / 0.309 | 0.315 / 0.312 | 0.215 / 0.447 | 10 / 6 | 2081 / 2139 | 269.4 / 271.0 |
| 2560×1440 | 0.473 / 0.485 | 0.450 / 0.476 | 0.465 / 0.625 | 10 / 6 | 2078 / 2111 | 269.4 / 277.6 |

The new pass reduces submissions at close zoom and spends more GPU time on coverage and material evaluation in that view. The 1440p maximum-zoom terrain sample rose from 0.580 to 0.990 ms. Timings are isolated draws from one run per build and size. Capture and desktop presentation are excluded. [Border design and visual evidence](BORDER_RENDERING.md).

## Perspective camera

Release MSVC on AMD Radeon RX 9070 GRE. Medians use the 18 common camera targets and six GPU draws per target. The old results are from checkpoint `a276a28`. The paired 3440×1440 rows use the current executable with different camera settings. The perspective changes visible relief and model coverage at the same anchor.

| Output and camera | Political GPU, ms | Terrain GPU, ms | Political CPU submit, ms | Ready, ms | Peak process working set, MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1920×1080 previous overhead | 0.309 | 0.312 | 0.132 | 2139 | 271.0 |
| 1920×1080 perspective | 0.336 | 0.338 | 0.134 | 2155 | 270.3 |
| 2560×1440 previous overhead | 0.485 | 0.476 | 0.122 | 2111 | 277.6 |
| 2560×1440 perspective | 0.541 | 0.553 | 0.134 | 2168 | 271.2 |
| 3440×1440 current overhead | 0.685 | 0.678 | 0.139 | 2088 | 271.2 |
| 3440×1440 perspective | 0.759 | 0.704 | 0.137 | 2074 | 270.5 |

The additional 3440×1440 Lombardy political close view took 0.679 ms overhead and 0.601 ms in perspective, with eight draw calls in both. The manifest records a modeled 43° tilt and a 50-unit eye height for this close view. The sample timings exclude readback and desktop presentation. Each row represents a single launch. [Camera and projection](CAMERA_AND_PROJECTION.md).

## Country labels

Release MSVC, AMD Radeon RX 9070 GRE, and the same 18 shared 11 November 1444 camera anchors at each size. The baseline is checkpoint `572d16f`. Each target uses six warmed frames after layout. The layout column reports the median and maximum among the 14 political views where labels are enabled. Timing excludes readback and desktop presentation.

| Capture | Political CPU submit, before → after | Political GPU, before → after | Terrain GPU, before → after | Cold label layout, median / max | Map import, before → after | Ready, before → after | Peak process working set, before → after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2560×1440 | 0.134 → 0.053 ms | 0.541 → 0.534 ms | 0.553 → 0.525 ms | 0.475 / 2.259 ms | 1573 → 1589 ms | 2168 → 2089 ms | 271.2 → 242.5 MiB |
| 3440×1440 | 0.137 → 0.059 ms | 0.759 → 0.729 ms | 0.704 → 0.698 ms | 0.587 / 2.441 ms | 1567 → 1608 ms | 2074 → 2107 ms | 270.5 → 250.3 MiB |

Both maximum layout measurements were in the British Isles view, where 95 and 101 labels fitted at the two respective resolutions. Before and after results come from one launch each. Startup, GPU and working-set differences include launch and scene variability. The timings do not isolate the memory footprint of the labels. [Country label rendering](COUNTRY_LABEL_RENDERING.md).

## Shared lighting

Release MSVC on AMD Radeon RX 9070 GRE. Before is checkpoint `d293fb0`. Each median uses the same 18 political or terrain cameras, with six warmed draws per camera. Readback and desktop presentation are excluded.

| Offscreen size | Political GPU, before → after | Terrain GPU, before → after | Political CPU submit, before → after | Import, before → after | Ready, before → after | Peak process working set, before → after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2560×1440 repeat | 0.518 → 0.518 ms | 0.519 → 0.523 ms | 0.052 → 0.052 ms | 1594 → 1605 ms | 2073 → 2096 ms | 241.5 → 244.2 MiB |
| 3440×1440 | 0.710 → 0.712 ms | 0.703 → 0.689 ms | 0.048 → 0.051 ms | 1602 → 1589 ms | 2086 → 2069 ms | 249.0 → 251.9 MiB |

The additional 1440p Lombardy terrain camera was 0.474 ms before and 0.502 ms after on the repeat pair. The first 1440p pair measured 0.545 → 0.531 ms for median political GPU time and had considerably higher process working-set peaks. Both sets of manifests are retained. The figures are spot measurements. They do not isolate shader compiler memory or predict display frame rate. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

## Vegetation and authored mesh levels

Release MSVC on AMD Radeon RX 9070 GRE. The previous checkpoint is `a9d48a0`. Each median uses the same 18 camera presets per map mode and six warmed draws per camera. CPU submit and GPU times exclude readback and display presentation. The previous checkpoint drew foliage only in close terrain views. The new measurements include terrain foliage at wider zoom and canopy over unpainted political land.

| Output | Political CPU submit | Terrain CPU submit | Political GPU | Terrain GPU | Startup to ready | Peak working set |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920×1080, before to after | 0.050 to 0.125 ms | 0.047 to 0.138 ms | 0.367 to 0.393 ms | 0.361 to 0.374 ms | 2104 to 2042 ms | 232.6 to 241.1 MiB |
| 2560×1440 repeat, before to after | 0.053 to 0.115 ms | 0.055 to 0.148 ms | 0.537 to 0.617 ms | 0.522 to 0.616 ms | 2064 to 2078 ms | 242.3 to 250.6 MiB |

In the separate 1440p test with the same placement and shader, adaptive levels submitted 72.3% to 81.5% fewer triangles than forcing the finest authored level across nine terrain views. The median reduction was 76.4%. Median GPU time moved from 0.692 to 0.601 ms. In Siberia at zoom 16, 506 instances went from 2,419,740 to 606,180 triangles and from 1.372 to 0.648 ms. The Canadian and Scandinavian fixtures submitted fewer triangles and recorded slightly longer GPU draws. The Siberian political panorama at zoom 6 submitted 2,292 tree instances at 0.611 ms total GPU draw time, compared with 0.412 ms with the canopy hidden. The standard 1440p pair had median draw counts of 9 to 11 for political and 8 to 12.5 for terrain. All launch and capture manifests are retained. [Vegetation rendering](VEGETATION_RENDERING.md).

## Seasonal terrain

Release MSVC on AMD Radeon RX 9070 GRE. Each warm pair uses the same 19 camera presets per mode and averages six GPU query draws per preset. The seasonal comparison is against `adbdebe`. Standard camera presets use 11 November 1444 and exclude readback and display presentation.

| Warm offscreen run | Political CPU submit | Terrain CPU submit | Political GPU | Terrain GPU | Startup to ready | Peak working set |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920×1080, before to after | 0.128 to 0.125 ms | 0.144 to 0.150 ms | 0.388 to 0.349 ms | 0.377 to 0.378 ms | 2104 to 2077 ms | 237.8 to 241.7 MiB |
| 2560×1440, before to after | 0.129 to 0.143 ms | 0.152 to 0.163 ms | 0.535 to 0.609 ms | 0.576 to 0.573 ms | 2080 to 2088 ms | 247.3 to 250.5 MiB |

The first paired run at 1440p measured 0.530 to 0.596 ms for political GPU time and 0.559 to 0.586 ms for terrain. At the fixed 1440p Agan camera, January averaged 0.764 ms with snow and 0.679 ms with snow disabled. The same site in July averaged 0.669 ms. Individual modes and runs varied. These spot measurements describe the tested hardware and scene settings. [Seasonal rendering](SEASONAL_RENDERING.md).

## Authored ground objects

Release MSVC on AMD Radeon RX 9070 GRE, with 2560×1440 offscreen capture. Each warmed comparison used 19 camera presets per mode and six draws per preset. Against `d11f9a5`, median GPU time moved from 0.559 to 0.530 ms in political mode and from 0.575 to 0.689 ms in terrain mode. Median CPU submission changed from 0.136 to 0.121 ms in political mode and from 0.150 to 0.156 ms in terrain mode. Startup to ready was 2126 to 2082 ms, with a peak process working set of 248.1 to 251.5 MiB.

The first terrain pair measured 0.574 to 0.606 ms. The standard terrain presets had equal draw counts before and after. In separate fixed-camera measurements, the ground layer added one draw in Cairo and one in Kalahari. Cairo measured 0.459 to 0.585 ms with the layer enabled and Kalahari measured 0.374 to 0.302 ms. These samples include normal GPU timing variability and exclude framebuffer readback and presentation. [Map object compatibility](MODEL_COMPATIBILITY.md).

## Static map modes

MSVC Release on AMD Radeon RX 9070 GRE. The warm 2560×1440 comparison uses 19 fixed presets per ordinary map mode, with six warmed draws per preset. The baseline is `b43b934`.

| Metric | Baseline | Current |
| --- | ---: | ---: |
| World import | 1585 ms | 1624 ms |
| Startup to ready | 2073 ms | 2118 ms |
| Peak process working set | 248.1 MiB | 251.1 MiB |
| Median political GPU time | 0.596 ms | 0.549 ms |
| Median terrain GPU time | 0.582 ms | 0.604 ms |
| Median political CPU submission | 0.130 ms | 0.133 ms |
| Median terrain CPU submission | 0.160 ms | 0.160 ms |

The 19 diagnostic views averaged six warmed draws each at a single overhead world camera. The median was 0.198 ms at 2560×1440 for vanilla and 0.142 ms at 1920×1080 for Anbennar. Framebuffer readback and display presentation are excluded. A first paired run recorded 0.552 to 0.567 ms for political GPU time and 0.577 to 0.586 ms for terrain. Both pairs are retained in the verification archive. [Static map modes](MAP_MODE_SUPPORT.md).

## Observer visibility

MSVC Release on AMD Radeon RX 9070 GRE at 2560×1440. The ordinary run uses 19 offscreen cameras per mode, with six measured draws per camera. Visibility remained disabled in both ordinary runs. All 38 framebuffer BMP files were byte-identical to `743d9cb`.

| Metric | Baseline | Current |
| --- | ---: | ---: |
| World import | 1688 ms | 1568 ms |
| Startup to ready | 2193 ms | 2052 ms |
| Peak process working set | 248.1 MiB | 250.8 MiB |
| Median political GPU time | 0.525 ms | 0.544 ms |
| Median terrain GPU time | 0.565 ms | 0.566 ms |
| Median political CPU submission | 0.117 ms | 0.132 ms |
| Median terrain CPU submission | 0.159 ms | 0.149 ms |

At the fixed northern Europe camera, GPU time was 0.505 ms fully visible and 0.687 ms with fog and terra incognita. The median of the eight active samples was 0.731 ms and two samples reached about 1.6 ms. CPU submission at that camera measured 0.037 ms clear and 0.045 ms for the first active observer. The active pass allocates a 14.06 MiB RGBA8 color copy at 1440p plus a 256 KiB lookup texture. These texture sizes describe GPU allocations, separate from process working set. Readback and desktop presentation are outside the timing. [Visibility rendering](VISIBILITY_RENDERING.md).

## Layered graphics

Release MSVC on AMD Radeon RX 9070 GRE. The untouched stock world produced 38 byte-identical offscreen 1920×1080 captures against `743d9cb`. Across 19 cameras per mode, median GPU time was 0.345 to 0.321 ms in political mode and 0.353 to 0.355 ms in terrain mode. Median CPU submission was 0.111 to 0.125 ms and 0.151 to 0.156 ms respectively. World import moved from 1621 to 1559 ms and startup from 2105 to 2048 ms in this pair. Peak process working set was 239.1 to 242.0 MiB.

| Mod smoke test | Startup to ready | Peak working set | Water CPU submission | Water GPU |
| --- | ---: | ---: | ---: | ---: |
| Anbennar | 2957 ms | 237.6 MiB | 0.039 ms | 0.074 ms |
| Elder Scrolls Universalis | 3581 ms | 241.9 MiB | 0.038 ms | 0.101 ms |

The mod water times average six warmed draws at a fixed open-water camera in the 1100×590 hidden preview. These small regional draws exclude framebuffer readback and presentation. Mod sizes and graphics inputs differ. [Graphical mod compatibility](GRAPHICAL_MOD_COMPATIBILITY.md).

## Landmark-fitted captures

The optional reference mode renders 3440×1440 frames on the AMD Radeon RX 9070 GRE. The fixed Caribbean view measured 1.744 ms in political mode and 2.186 ms in terrain mode on the GPU. The closer Mediterranean camera measured 0.838 and 1.705 ms. These are six-draw means, without readback or desktop presentation. A separate ordinary 1920×1080 run reproduced all 38 images from `8b40581` byte for byte. Median ordinary political and terrain GPU time was 0.345 and 0.356 ms, compared with 0.321 and 0.355 ms at the previous checkpoint. Startup to ready was 2090 ms and peak process working set was 241.6 MiB. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

## Surface probes

Both ordinary 1920×1080 comparisons against `549484e` produced 38 byte-identical frames. In the warm run, median political GPU time was 0.338 to 0.331 ms and median terrain GPU time was 0.357 ms in both builds. Median CPU submission was 0.123 ms for political and 0.159 to 0.161 ms for terrain. Startup was 2091 to 2122 ms and peak process working set was 239.0 to 241.9 MiB. The diagnostic textures and shader are outside this ordinary run. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

## Experimental water refraction

Release MSVC on AMD Radeon RX 9070 GRE. All 38 ordinary 1920×1080 frames are byte-identical to `4f8dad1`. Peak process working set was 239.0 MiB at the baseline, 242.0 MiB with the new default build, and 245.9 MiB in the warm opt-in run. Startup to ready was 2070, 2091 and 2085 ms respectively.

| Caribbean at 1920×1080 | CPU submission | GPU time | Refraction target rebuilds in six frames |
| --- | ---: | ---: | ---: |
| Default, fixed camera | 0.053 ms | 0.242 ms | 0 |
| Refraction, fixed camera | 0.043 ms | 0.247 ms | 0 |
| Default, moving camera | 0.043 ms | 0.239 ms | 0 |
| Refraction, moving camera | 0.064 ms | 0.358 ms | 6 |

The camera advances horizontally before each moving frame. Readback and presentation are outside these timings. [Experimental water refraction](WATER_REFRACTION.md).
