# Water normal and clock verification

This page records the initial waveform and approximate-camera study. The later [Kerch calibration](KERCH_WATER_CALIBRATION.md) matches the camera and updates the active vanilla clock.

## Installed shader readback

`tools/probe_eu4_glsl.py` reads the installed `pdxwater.shader`, `pdxmap.fxh`, `constants.fxh` and `defines_glsl.fxh`. It selects the sea and lake normal functions, their tile and time constants, and Mercator's actual GLSL normal function. The probe sends them to the local driver in memory. All three functions sample the same locally loaded `map/terrain/noise-2d.dds` in an OpenGL 4.3 core context. The stock DDS is 256×256 uncompressed BGRA with one level. The readback uses logical RGB, wrap addressing and linear filtering. Output is numeric error from an RGBA32F framebuffer.

The three sampling patches span close and wide footprints and coordinates on both sides of the horizontal texture seam. Each patch is drawn at 0, 0.8, 2.12 and 13.7 seconds. The installed sea and lake normals agreed at every one of the 12,288 matched samples. Mercator agreed with the installed functions when the source clock input advanced by 14/3 units for each precalibration Mercator second. Mean per-component error stayed around 1e-8 for eleven draws and reached 4.8e-5 in one, with a worst component error of 0.000515. Feeding the same numeric time to both sides instead produced 0.036–0.039 mean per-component error at nonzero phases. The conversion describes the current Mercator coefficients relative to the constants in the installed source. It does not identify the live engine's clock units or its values for `MAP_POW2_X/Y`.

The source-driven preview mode (`MERCATOR_WATER_REFRACTION=2`) now uses the two moving noise samples directly. The stock `waternormal.bmp` is a constant RGB (129, 129, 255). Its extra legacy contribution biased each horizontal component by about 0.00141 before normalization. This texture is absent from the source-driven runtime bindings. The diagnostic `legacy-static-normal` can restore it for a paired test. In the fitted Caribbean and East Asia samples, removing the bias changed mean absolute RGB by 0.10–0.11 per channel. This accounts for very little of the remaining color or fine-detail discrepancy.

## Captured motion

The two paused Black Sea sequences each have 15 fixed-camera frames on 11 November 1444. The native 3440×1440 JPEG captures converted to BMP had a median acquisition interval of 233.5 ms. Mercator rendered 1920×1080 BMPs at 234 ms between supplied visual timestamps. Both cameras are at maximum zoom. Their world-to-pixel footprints and lighting composition differ. Each sample covers a 300×140 offshore crop without screen UI. Fine detail is the RMS luma residual from the four neighbors two pixels away. Motion uses mean absolute luma change between adjacent frames. The displacement estimates are the two strongest local peaks of the normalized cross-correlation of adjacent high-pass frames, in top-origin screen pixels.

| Sequence | Fine detail RMS | Adjacent luma change | Main displacement peaks |
| --- | ---: | ---: | --- |
| Native EU4 | 5.617 | 7.982 | (−3, −3), (+6, 0) |
| Mercator current clock | 4.282 | 6.005 | (−10, −7), (+16, +1) |
| One source clock unit per second | 4.301 | 5.660 | (−3, −1), (+4, 0) |
| One and a half source clock units per second | 4.316 | 5.774 | (−4, −2), (+6, 0) |

The slower 1.5-unit sample is closer to the observed native screen displacement. The earlier checkpoint kept its clock because the camera scales differed. Changing the clock has little impact on fine texture contrast. Over every other native frame, total high-pass RMS was 5.61 and the temporal mean image was 2.01, consistent with predominantly moving detail in this crop. The wider native screenshots offer weaker evidence for the source of their visible repeating pattern. That component and the remaining close-zoom contrast need separate sampling and composition evidence.

## Reproduce

Run the standalone OpenGL commands in [the shader audit](EU4_SHADER_AUDIT.md) for the numeric readback. Set `MERCATOR_WAVE_CLOCK_STUDY=1` and `MERCATOR_PARITY_SIZE=1920x1080` for the existing `--eu4-map-parity ASSETS EU4_ROOT OUTPUT` command. `water-study.tsv` records the speed relative to Mercator's running clock and the GPU duration for each phase. The benchmark averages six warmed GPU draws per frame. The Black Sea medians across phases were 0.179–0.182 ms and the Crimea medians were 0.213–0.217 ms on the Radeon RX 9070 GRE. These are synchronized map draws.

The normal 1920×1080 capture run initialized in 2.51 s with a 328.7 MiB peak working set in this run. All 38 ordinary captures matched the preceding checkpoint byte for byte. The 13 targeted vanilla tests passed, and the separate live source-driven preview verified its texture bindings and wrote 15 animated frames at each of five paused views, including Lake Superior. [Close-zoom water surface](WATER_SURFACE.md).
