
# Water rendering

The Windows preview uses Alice's existing GL context, mesh and presentation loop. Water membership comes from the authoritative province raster and includes lakes. The optical surface runs in the wrapped map shader. It leaves the province IDs, owner data and picking unchanged.

| Shader input | Texture unit | Installed source or derivation |
| --- | ---: | --- |
| Refracted bed tint | 2 | `map/terrain/colormap_summer.dds`. The shader samples the installed field at a shallow, normal-dependent offset. |
| Geographic water color | 3 | `map/terrain/colormap_water.dds`, with original mip levels. |
| Bed height | 10 | Read-only `heightmap.bmp` selected by `map/default.map`. The preview averages into a half-resolution height texture. |
| Optional base normal contribution | 11 | `map/terrain/waternormal.bmp`. The stock installation's pixels are uniformly (129,129,255). |
| Moving normals | 12 | `map/terrain/noise-2d.dds`, installed RGB channels and authored mip levels. Stock file has one level and uses linear filtering. |
| Reflections | 14 | `map/terrain/reflection.dds`, all six compressed faces with their 11-level chains. |

The original `gfx/FX/pdxwater.shader` describes an RGB noise function with two scroll rates and scales, geographic water color, depth-dependent blending, reflected-ray cubemap sampling and a directional specular response. The shipped normal bitmap contains no spatial variation. The former Mercator used its two-dimensional noise primarily through a narrow highlight, and generated lower-resolution noise levels. Following the diffuse and reflected surface paths restored practical animation after the authored-level fix.

`world_preview_map_glsl.hpp` combines the original color fields with a shoreline factor derived from geographic height. This replaces the former additive blue halo. The local surface normal contributes to reflected direction, diffuse and specular intensity. Repeated UV coordinates use common world coordinates on both sides of the seam. Explicit UV derivatives control texture sampling. The ordinary path approximates the optical surface with color fields under both preview projections. An opt-in underwater scene target now uses the installed seabed tile and screen-space wave displacement. Individual lake depth, native eye position and light defaults, exact temporal scales, ice, river-mouth blending, foam and intertidal masks remain unverified. [Experimental water refraction](WATER_REFRACTION.md).

`world_preview_win.cpp` uses a monotonic steady-clock epoch for wave time. Calendar speed and terrain-mode blending are separate. When a modal event delays drawing, the visual clock catches up from the elapsed timestamp. Static diagnostic map modes intentionally use unanimated data colors.

An aligned Caribbean sample measured 27.2 luma levels of near-to-far contrast in the native lobby and 8.2 in the earlier Mercator scene. The installed water colormap sampled by Mercator carries 20.2 levels across the same screen bands. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

See [live validation](WATER_ANIMATION_VALIDATION.md) and [texture formats](TEXTURE_FORMATS.md).

[Close-zoom water surface measurements](WATER_SURFACE.md) cover the corrected sky lookup and near-camera composition.

The source-driven refraction mode omits the constant legacy normal texture. Its moving noise matches the installed source function at equivalent phase. Vanilla now advances the original phase law at one source clock unit per wall second. [Kerch water calibration](KERCH_WATER_CALIBRATION.md). [Water normal and clock verification](WATER_WAVE_TIMING.md).

Automatic close-water filtering commonly selects cubemap levels 5–6 in the registered Kerch comparison. The preview supports an optional close-zoom mip limit for testing original reflection texture detail. [Close-water reflection filtering](WATER_REFLECTION_FILTERING.md).

## Registered Baltic and Black Sea colour (live view)

In the registered live Baltic view (see [mid-zoom borders](BORDER_RENDERING.md#mid-zoom-political-borders-live-baltic-view)),
`tools/map_parity/water_profile.py` averages water colour by distance to the nearest land texel. Both
renderers brighten within about 3 texels of the shore by a similar amount. The gap is an offset over the
whole sea: EU4's Baltic is about (96, 102, 114) offshore against Mercator's (64, 91, 117), and the Black Sea
(71, 86, 107) against (59, 88, 114). Blue matches; EU4 adds red and green, more in the north. Both use the
installed water colour map, so the difference lies in shading (reflection, seasonal light). It is recorded,
not changed: one view at one zoom is not enough to retune the Kerch-calibrated water model.
