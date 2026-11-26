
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

### Changes from the registered view (2026-11-26)

The installed `pdxwater.shader`, `pdxmap.shader` (`PixelShaderUnderwater`), `restorescene.shader` and
`standardfuncsgfx.fxh` were read to compare the composition. Two differences were changed; the measurement
is `tools/map_parity/water_grain.py` (mean RGB and 7×7 high-pass luma RMS in fixed offshore boxes).

1. EU4 grades every frame with `restorescene.shader`: seasonal HSV and colour balance interpolated by
   latitude, then `Levels(0.04, 0.8)`. Mercator's existing port of that pass is now on by default for the
   installed map (`MERCATOR_SCENE_RESTORE=0` disables it). Undoing EU4's grading for 11 November recovers
   its pre-grade water: Baltic (77, 92, 126), Black Sea (52, 79, 106).
2. EU4's underwater pass fades the seabed to the water tint below height 17, so deep water carries no land
   colour. Mercator blended at least 34% of the land colour map into all water; land colour now appears only
   in the shallows.

| Box (EU4 screen) | EU4 RGB / grain | Before RGB / grain | After RGB / grain |
| --- | --- | --- | --- |
| Baltic, open | (101, 99, 112) / 7.7 | (75, 89, 113) / 5.0 | (88, 93, 106) / 5.8 |
| Baltic, south | (101, 106, 117) / 5.5 | (73, 94, 115) / 3.5 | (88, 98, 110) / 4.1 |
| Black Sea | (73, 87, 102) / 6.8 | (65, 88, 104) / 6.8 | (72, 90, 99) / 7.5 |

Because grading stretches contrast by about 1.3×, ordinary border opacities are scaled by 0.8 while it runs,
which keeps the measured border contrasts from the mid-zoom calibration.

Tried and not kept, because they measured worse here: a literal port of EU4's seabed lighting (tile in the
17–18.5 band, normal scaled by (h/19)³; total error 92 against 60), the optional seabed refraction modes
(`MERCATOR_WATER_REFRACTION=1/2`), and snow on water. EU4 does apply `ApplySnow` to water (its surface at
height 19 is above `SNOW_START_HEIGHT` 18), but 11 November is outside the authored winter window.

Open: the Baltic stays 6–13 levels darker with less grain. EU4's frame also carries fog of war for
provinces France cannot see (`GetFoW` scales water and adds animated noise) and a screen-space refraction
offset of up to 0.15 of the viewport (`vRefractionScale * 0.15`) that depends on EU4's depth buffer. The
Mercator capture is fully visible and overhead. Only one view, date and zoom informed these changes.
