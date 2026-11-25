# Close-zoom water surface

## Reflection and composition

The installed `reflection.dds` stores six BC1 faces at 1024×1024 and 11 authored levels. A sparse decode of its base level measured luma standard deviation of 54.2 on +Y and 0.09 on −Y. Mercator uses a Y-up lighting basis and uploads the faces in DDS order. Its former lookup negated Y after reflecting the view ray. Overhead rays therefore hit the almost uniform underside. The installed desktop water effect preserves the reflected ray's vertical direction. Mercator now uses the upward sky face in the material and in the reflection probe.

The renderer retains the overview palette blend through zoom 8. With automatic shading the full water material takes over smoothly by zoom 26. An explicit `MERCATOR_WATER_SHADE` value between 0 and 1 keeps its existing fixed-strength behavior. The opt-in seabed pass remains separate and off by default. Coastline geometry and province ID sampling use the existing path.

## Captures and measurements

The native viewport was 3440×1440 on 11 November 1444, paused in a new Ottoman scenario and repeatedly zoomed in around the Kerch Strait. Its fixed-camera sequence has 15 JPEG screen captures with a median acquisition interval of about 233 ms. Mercator used its maximum zoom of 45, a 1920×1080 framebuffer and 15 fixed-camera phases spaced 160 ms apart. The Mercator captures cover the coast and open Black Sea separately. The samples represent corresponding shore and offshore water. Projection, sampling footprint and temporal cadence differ.

Luma uses displayed 8-bit RGB. Fine detail is the RMS residual from each pixel's four neighbors two pixels away. Motion is the mean absolute luma change over adjacent frames. The stills use the first recorded phase for each renderer.

| Region and measure | Native | Former Mercator | Cubemap correction only | Both corrections |
| --- | ---: | ---: | ---: | ---: |
| Shore mean luma | 95.86 | 84.59 | 85.77 | 90.71 |
| Shore fine detail | 6.12 | 0.50 | 3.54 | 5.51 |
| Shore motion | 7.55 | 0.67 | 4.70 | 7.33 |
| Offshore mean luma | 65.36 | 76.77 | 70.66 | 67.12 |
| Offshore fine detail | 5.56 | 0.40 | 2.78 | 4.33 |
| Offshore motion | 7.98 | 0.55 | 3.74 | 5.85 |

On the corrected Mercator offshore view, omitting the cubemap lowers fine detail from 4.33 to 0.41. Disabling both moving normal samples lowers it to 0.33. Disabling either sample alone lowers it to 2.07 or 1.79. The static normal accounts for only 0.01 of offshore fine detail. Removing specular changes mean luma by 0.04. Fixing Fresnel at its 0.24 base changes mean luma by 0.32. The depth-weighted bed colormap accounts for 20.86 levels of mean shore brightness in the same isolation test. Removing the preview's wave diffuse multiplier raises shore luma by 4.85 and offshore luma by 3.76. This makes the diffusely lit shore closer in that sample and the offshore color farther away. These changes interact in the composed framebuffer.

Two interleaved 1920×1080 runs on Radeon RX 9070 GRE put median GPU time across political views at 0.331–0.356 ms before and 0.353–0.363 ms after. The terrain range was 0.379–0.410 ms before and 0.356–0.376 ms after. Peak working set was 239.2 MiB before and 241.8–241.9 MiB after. This is a small capture benchmark with the native game paused on the same machine.

## Repeat the study

```powershell
$env:MERCATOR_WATER_STUDY = '1'
$env:MERCATOR_PARITY_SIZE = '1920x1080'
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\comparison"
Remove-Item Env:MERCATOR_WATER_STUDY,Env:MERCATOR_PARITY_SIZE
```

The study substitutes individual material inputs at a fixed 0.8-second phase, repeats the baseline, then records both versions as the wave clock advances. `water-study.tsv` records poses, time and GPU duration. The ordinary GLSL variant omits study controls. The optional CTest `mercator_gpu_water_surface` tests the two compositions and verifies that motion strengthens on a fixed close-zoom view. The live GPU test checks independent wall-clock animation while the calendar is paused, including a maximum-zoom Pacific view.

[Installed shader and host-binding audit](EU4_SHADER_AUDIT.md).

[Scene restore comparisons](SCENE_RESTORE.md) measure how the final color transform changes close and distant water.

The newer matched-cadence Black Sea study measures screen displacement and fine-detail contrast independently. [Water normal and clock verification](WATER_WAVE_TIMING.md).
