
# Water animation validation

## Reproduction

Build the Windows Release executable with the pinned SDK. The following uses the ordinary world-preview window loop with a real clock. It visits five fixed cameras and closes automatically after the last sample. The default preview has no selected country and the calendar remains paused throughout the capture. Set `MERCATOR_WATER_CAPTURE_HIDDEN=1` for unattended runs. Omit that variable to see the views in the app.

```powershell
$env:MERCATOR_WATER_CAPTURE = 'C:\path\to\water-capture'
& .\build-engine\Release\Mercator.exe --eu4-map 'C:\path\to\Mercator' 'D:\path\to\Europa Universalis IV'
& .\tools\export_water_evidence.ps1 -CaptureDirectory $env:MERCATOR_WATER_CAPTURE -Destination 'C:\path\to\wave.gif'
```

Each frame is read from the back buffer immediately before its successful `SwapBuffers` call. The program verifies the active water uniform, increasing shader time, all six resource bindings, camera position, game pause state and absence of selection. Every pixel in the inner comparison rectangle is checked against the CPU province raster before recording. Borders, rivers, labels, markers and sites are disabled in the evidence run. The outer captures retain the entire 1100×590 map viewport for visual comparison.

The recorded PNG/BMP frames and GIF use rendered pixels without color enhancement. Playback uses the timestamps from the manifest, rounded to GIF centiseconds. The clip covers 15 samples, spaced approximately 160–167 ms apart. A repeat extension permits looping. It does not interpolate the end back to the start. `water.tsv` includes the original province ID, location, zoom, capture size, measured clock, frame differences, CPU submission interval and swap call duration. Full animation timing remains distinct from application frame pacing.

## Results on the local AMD Radeon RX 9070 GRE

Each row averages 14 consecutive frame differences. The first sample has no predecessor. Mean RGB change is in encoded 8-bit levels per channel. The pixel percentage counts pixels with at least one channel changing by two levels or more. The same water-only rectangle and camera are used for baseline and revised captures.

| Stationary scene | Zoom | ROI | Mean RGB change before / after | Pixels changing 2+ levels before / after | Peak single-channel change before / after |
| --- | ---: | --- | ---: | ---: | ---: |
| Western Pacific, mid | 6 | 224×128 | 0.030 / 0.524 | 0.00% / 8.78% | 1 / 4 |
| Western Pacific, close | 18 | 224×128 | 0.112 / 0.668 | 0.00% / 16.81% | 1 / 5 |
| Sea of Azores | 12 | 224×128 | 0.096 / 0.703 | <0.01% / 19.71% | 2 / 6 |
| Western Mediterranean | 8 | 56×32 | 0.091 / 0.609 | 0.00% / 13.42% | 1 / 4 |
| Lake Superior | 22 | 112×64 | 0.136 / 0.762 | 0.012% / 22.17% | 2 / 5 |

The baseline came from the working rendering settings at `55f62d7` plus capture instrumentation. The first material revision still generated mip levels for the one-level noise texture. Its measured percentage stayed below 0.5% at all views. Keeping the source level restored much of the motion without raising the light intensity. The dedicated `mercator_gpu_water_runtime` CTest expects at least 2% of compared pixels per fixed view to change by two levels across the sampled transitions. The margin accommodates clock and driver variation. The earlier one-pixel style of check remains useful for isolating shader responsiveness and cube participation in a fast regression.

Median CPU submission in the capture was 0.012–0.014 ms per sampled frame both before and after. Median present-call durations ranged from 0.025–0.033 ms in these sampled frames. Framebuffer readbacks occur before the present interval. These figures are neither FPS nor latency to an on-screen scanout.

At the Mediterranean camera, the baseline had an electric blue band around the Italian and Balearic islands. The revised frame has a quieter slate-blue surface and localized pale shallows. It remains a flat-projection comparison with different camera scale and viewport from the native 1444 lobby. Native timing, refracted terrain parallax and ice remain open.
