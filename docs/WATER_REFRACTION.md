# Experimental water refraction

Set `MERCATOR_WATER_REFRACTION=1` before launching the preview to enable the optional seabed pass. The ordinary shader remains the default. The experiment is available on locally installed mod layers when the resolver supplies the underwater tile and the other water inputs.

```powershell
$env:MERCATOR_WATER_REFRACTION = '1'
$env:MERCATOR_SURFACE_PROBES = '1'
$env:MERCATOR_REFRACTION_BENCH = '1'
$env:MERCATOR_PARITY_SIZE = '1920x1080'
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\refraction"
Remove-Item Env:MERCATOR_WATER_REFRACTION,Env:MERCATOR_SURFACE_PROBES,Env:MERCATOR_REFRACTION_BENCH
```

The probe writes the unrefracted bed sample as `water-refraction.bmp`. The timing manifest `moving.tsv` covers fixed and moving versions of the same camera. Enable `MERCATOR_REFERENCE_POINTS` separately to fit the rendering to a recorded native view. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

## Render path

The installed shader declarations describe an underwater terrain pass and a later screen-space refraction sample. The local map also supplies `map/terrain/underwater_terrain.dds`, a 128×128 BC3 texture with eight mip levels. Mercator resolves this tile through the existing asset loader. Its use here follows the asset name and the underwater sampler's material role. The native executable's exact texture binding has not been verified.

The first pass draws the existing world mesh into a half-resolution color and depth framebuffer. The bathymetry texture lowers seabed vertices in perspective. Sea and lake membership comes from the source province raster. The seabed uses the installed diffuse tile, geographic colormaps and world normal. The framebuffer alpha records where that pass wrote a valid bed sample.

The surface shader samples the target in the same viewport space and displaces the sample with the animated wave normal. It uses the undisplaced sample or the color-field path when the warped coordinate crosses invalid coverage. The existing reflection cubemap, seasonal light and wave clock still participate in the final composition. Only changes to the camera, viewport, relief or seabed lighting rebuild the cached bed target. Wave animation continues on the stationary scene.

## Native comparison

The two fitted 11 November 1444 lobby views keep the province raster and coastline masks identical between runs. Measurements sample encoded luma in the same screen-distance bands used by the surface diagnostics. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

| View and coast distance | Native EU4 | Ordinary Mercator | Experimental refraction |
| --- | ---: | ---: | ---: |
| Caribbean, 3–4 px | 99.0 | 83.4 | 80.1 |
| Caribbean, 31–50 px | 71.8 | 75.2 | 71.1 |
| East Asia, 3–4 px | 116.9 | 88.9 | 85.1 |
| East Asia, 31–50 px | 73.1 | 78.2 | 74.6 |

The experiment brings the outer bands closer to the native sample and dims the already-muted nearshore bands by another 3–4 luma levels. It therefore stays opt-in. Exact coastal light, native material mixing, underwater object passes and lake-specific refraction remain open. These results cover two fixed low-zoom views.

The OpenGL regression checks that the target contains seabed data, the opt-in path changes water pixels, the cached image survives wave-clock changes, and camera motion regenerates the target. It also verifies that the sampled original province remains pickable. Anbennar and the procedural mod regression use the same asset resolver. A separate paused window run confirmed animation with the option enabled in the Pacific, Atlantic, Mediterranean and Lake Superior. Its mean share of pixels moving by at least two RGB levels ranged from 10.20% to 13.91% across five views. [Water animation validation](WATER_ANIMATION_VALIDATION.md).

[Depth-dependent underwater lighting](UNDERWATER_LIGHTING.md) documents the second experimental donor, its vanilla coastal comparisons and how it combines with scene restore.
