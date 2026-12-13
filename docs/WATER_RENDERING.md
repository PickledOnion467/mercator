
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

## EU4's own water shader (2026-12-13)

The installed map's sea is now drawn with a literal port of `gfx/FX/pdxwater.shader` (`eu4_water_surface` in
`world_preview_map_glsl.hpp`) instead of the fitted material above, which remains for the refraction and study
experiments. The inputs are traced in eu4.exe:

- **Textures.** FUN_141301b40 loads the map textures into numbered slots; FUN_1412e6fc0 binds the water sampler list
  in order. WaterNoise (sampler 4) is `fractal_noise.tga` (slot 0xc), a true normal map. Mercator had used
  `noise-2d.dds`, which eu4.exe never opens. WaterNormal (`waternormal.bmp`) is bound but the shader never samples it, so
  Mercator's extra 0.12 waternormal term is gone. WaterColor is `colormap_water.dds` and the cube is `reflection.dds`.
- **Refraction.** WaterRefraction is the underwater pass (`pdxmap.shader` PixelShaderUnderwater, drawn by FUN_1412e6890).
  It binds TerrainDiffuse = `underwater_terrain.dds` (tiled map size / 32), HeightNormal = `world_normal.bmp` and
  TerrainColorTint = `colormap_water.dds`: tile to tint between heights 17 and 18.5, the normal faded by (h / 19)^3, then
  half-Lambert map lighting at intensity 1.5. Mercator evaluates it at the map point the refracted screen sample shows
  (offset -normal.xz x saturate(5 - 5 z/w) x 0.15 of the screen, near 5 and far 4000).
- **Height scale.** FUN_1412e6890 writes 0.2 (DAT_141dc1540) into `vBorderLookup_HeightScale.y`, so EU4's world height
  is heightmap code x 0.2 (sea level 19 at code 95). The water port uses it, and so now do Mercator's relief and its snow heights (preview_height_code_scale, the
  untraced 0.28 before: at 0.28 EU4's SNOW_START_HEIGHT 18 was reached at code 64 instead of 90). Still Mercator's own:
  the relief's zoom fade (zoom 3 to 12) and its per-row step limit.
- **Composition.** As written: fresnel 0.25 + 0.75 (1 - 0.5 N.V)^10, refraction lerped 0.3 toward the province-tinted
  water colour, distance fog toward FOG_COLOR, specular saturate(pow(H.N, MAP_SIZE_X x 0.9) x 3). `MAP_POW2_X/Y` are 1
  (FUN_14088a710, DAT_142453ec9 clear). The wave scroll equals Mercator's existing rates (vTimeScale = 0.5 / 300).
- **Grade after fog.** EU4 applies GetFoW inside every map shader (terrain, water, borders, rivers, meshes, map names)
  and grades the result with `restorescene.shader`. Mercator graded first and fogged afterwards, which left fogged dark
  water too bright under Levels(0.04, 0.8); the grade now runs after the fog pass.

Measured against `mm_2_political` (mean RGB, EU4 shifted 20 px): visible Quiberon Bay (76, 90, 105) against EU4
(73, 91, 115); fogged open Atlantic (36, 40, 46) against (26, 30, 38), from (34, 43, 52) before; the far north now
matches. Fine wave grain in the Channel is 3.2 against EU4's 3.5 (was 1.4).

Open: deep water stays about 10 levels bright and grainier (3.7 against 2.4); not modelled are the shadow term
(SHADOW_WEIGHT_WATER 0.5), ice and snow. Fog of war's strength `vFoWOpacity_Time.x` is renderer +0xfc, copied from
the province-name fade +0x640 (FUN_1410a59a0), so EU4's fog is fully on below NGraphics.DRAW_DETAILED_CUTOFF and fades
out above it; Mercator now does the same. EU4's GetFoW is saturate(alpha + 0.5 + wave); Mercator now adds the visible share the same way (it
blended linearly before), so fog edges reach full brightness halfway across. (An earlier note here said EU4 fogs the Côte d'Argent sea zone (1276) on day zero: wrong. It borders French Saintonge (4111, 17 shared pixel edges) and is clear in both.)

Political sea tint (later the same day): Mercator's political palette gave every sea and lake its fitted `ocean`
colour (44, 83, 113) at full alpha, and every map mode but trade copies that palette. EU4's water shader blends toward
the province colour by its alpha, so the sea was pulled toward that grey-blue. Sea and lakes now carry no alpha
(the RGB stays for the older water path); the trade mode still colours its nodes' sea. EU4's deep sea also varies by
about +-25% between the twelve captures at the start position (fog-of-war shimmer and cloud shadows move), so the
comparison now uses their mean: open Atlantic (30, 34, 41) against (29, 33, 42), the Channel (32, 39, 47) against
(33, 40, 49). Deep Biscay remains brighter and less blue: (28, 31, 35) against (22, 25, 32).

The dark blotches over EU4's fogged open sea are GetFoW's noise (Fogofwar.dds at map position / 256, drifting by time x 0.02, with a +-0.1 shimmer of phase frac(time / 10)), not cloud shadows: EU4 ships no cloud texture or shader, and its shadow map comes from models. Mercator draws the same noise at its own clock, so single frames do not line up; deep Biscay (28) lies at the top of EU4's range over the twelve captures (17 to 29).

Fog edges: with GetFoW's saturate(alpha + shade) in place of the linear blend, the 138k pixels the change touched on mm_2_political average luma 76.6 against 76.8 for the mean of EU4's twelve start captures (63.7 before).
