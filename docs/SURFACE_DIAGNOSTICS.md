# Surface diagnostics

The optional OpenGL surface pass uses the preview's map mesh, projection, relief, terrain inputs and material bindings. It loads the full-resolution source height and river rasters and compiles its shader when requested. The ordinary preview uses its existing shader.

## Captures

```powershell
$env:MERCATOR_SURFACE_PROBES = '1'
$env:MERCATOR_PARITY_SIZE = '1920x1080'
& .\build-engine\Release\Mercator.exe --eu4-map-parity "C:\path\to\Mercator" "D:\path\to\Europa Universalis IV" "C:\path\to\surface-captures"
Remove-Item Env:MERCATOR_SURFACE_PROBES
```

This writes the scene and 19 diagnostic BMPs at a fixed Caribbean camera. You can also set `MERCATOR_REFERENCE_POINTS` and the native image dimensions. In reference mode each fitted camera gets its own probe directory. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

| Probe | Meaning |
| --- | --- |
| Province raster | Compact ID low byte in red and high byte in green. Blue is zero. |
| Terrain raster, heightmap and river raster | Original terrain index, decoded height value and river code encoded as 8-bit grayscale. Height uses the authored indexed BMP palette and row orientation. |
| Atlas index | Four-by-four base material tile or its special snow or water class. Magenta indicates an unavailable tile or source. |
| Terrain and water normals | The normal sampled by the material pipeline, mapped from signed east/up/north to RGB. The terrain view combines the macro slope and detailed tile normal. |
| Water depth | Positive difference between coastal height and the filtered bathymetry sample, shown in grayscale in original height codes. |
| Shallow-water weight | The actual depth-based interpolation weight, between zero and one. |
| Coastline mask | Ochre marks cardinal land and water transitions, cyan marks lake-side transitions, and blue shades distinguish water from land. This exposes the raster outline before curve and stroke rendering. |
| River classes | Raw codes 0–2 use individual colors for endpoints and junctions. Blue marks codes 3–5 and pale cyan marks 6–11. Segment width is derived from neighboring codes during river construction. |
| Texture coordinates | Normalized raster U and V in red and green. U wraps east to west. |
| Ambient and diffuse | Separate terrain light terms with the current seasonal multiplier. |
| Water specular | The directional water highlight before combination with the rest of the water surface. |
| Political coverage | Alpha of the current ownership palette on land. |
| Water colormap and reflection | The installed geographic color and the reflected sample from the cubemap, before composition. |
| Water refraction | The undisplaced seabed target when the experimental refraction path is active. [Experimental water refraction](WATER_REFRACTION.md). |

`texture-bindings.tsv` records the texture unit selected by each ordinary map sampler, the actual bound object, level-zero dimensions and the OpenGL internal format. `province-picking.tsv` compares CPU terrain-ray picking with the compact ID read from the GPU raster pass on a 5×5 screen grid. It lists original province IDs beside compact IDs. `probe-camera.tsv` records the camera, wave timestamp and coastal height datum. Candidates for label placement, glyph bounds, scene objects and vegetation still need their own overlays.

## Caribbean sample

The 3440×1440 camera has a landmark RMS error of 0.81 pixels against the native 1444 lobby. The 250×121 crop covers Cuba, Hispaniola, Jamaica, Puerto Rico and surrounding water. Samples come from open-water pixels classified by the Mercator coastline mask. The distance bands use four-neighbor screen distance from the raster coast mask. The first two pixels are excluded to limit sensitivity to alignment and shoreline antialiasing. These values are luma computed from the displayed 8-bit RGB values.

| Distance from coast | Native luma | Mercator luma | Sampled water colormap luma | Mean shallow-water weight |
| --- | ---: | ---: | ---: | ---: |
| 3–4 px | 99.0 | 83.4 | 52.7 | 0.236 |
| 5–8 px | 91.1 | 80.7 | 47.0 | 0.126 |
| 9–15 px | 86.3 | 78.9 | 41.8 | 0.107 |
| 16–30 px | 82.0 | 77.5 | 38.9 | 0.049 |
| 31–50 px | 71.8 | 75.2 | 32.5 | 0.011 |

In this capture the native near-to-far contrast is 27.2 luma levels. The sampled Mercator water colormap carries 20.2 levels of contrast and the composed Mercator scene carries 8.2. The raw coastline mask stays aligned with the islands. The difference lies in how the water surface is composed in this view. The installed native shader also samples rendered scene refraction. Mercator blends the geographic water color, terrain color field, cubemap and base ocean palette. The table characterizes one fixed still and distance distribution. [Water rendering](WATER_RENDERING.md).

The GPU tests verify exact province, terrain, height and river bytes against the decoded map and test the moving water normal with a fixed open-Atlantic camera. Both captured views agreed on all 25 sampled original province picks. The close standalone and landmark-fitted runtime commands also emit the refraction layer.
