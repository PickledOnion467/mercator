# Vanilla river material

The vanilla EU4 world preview draws rivers with the installed river materials by default. Set
`MERCATOR_RIVER_MATERIAL=0` to use the flat river strokes instead. The renderer also falls back to the strokes when
the settings or required assets are unavailable. The province raster, hit testing, border geometry and underlying world
state share their existing paths.

## Material and coordinates

The installed `gfx/FX/river.shader` declares a moving diffuse surface, two samples of its moving normal, a stationary bottom diffuse and normal, and geographic tinting. The stock local inputs used here are `RiverSurface_diffuse.dds`, `RiverSurface_normal.dds`, `Riverbottom_Diffuse.dds` and `River_normal.bmp`. All four are 1024×128. The three DDS files supply 11 authored mip levels. Both diffuse textures are BC3 and the surface normal is BC1. The riverbed normal is BGR24 in its BMP file and is uploaded as decoded RGB. Longitudinal sampling repeats for all four textures. Across the channel, the moving normal repeats and the remaining textures clamp. Filtering is linear with interpolation across mip levels.

The same top-origin, wrapped river raster used for the strokes supplies the endpoints. At load time contiguous quarter-texel distances start from source markers. Each disconnected source-less component starts from its first raster cell. Shared endpoints have matching longitudinal coordinates, including at the horizontal seam. The two existing width groups and their zoom fade are retained. The new renderer packs two distances into the existing 12-byte river segment record. This buffer stays the same size and is uploaded with the existing tile batches.

Mercator uses a local tangent basis with the geographic normal, two moving normal samples, normal-driven bottom distortion, the original bed alpha mask, the season-blended geographic color, and a glint weighted by surface alpha and channel position. It uses the host preview's camera vectors, lighting inputs and visual clock. Pausing the historical calendar leaves river ripples moving. The preview's water-animation toggle stops their clock contribution.

This milestone verifies material contribution and motion at two stock river locations. The installed engine's spline generation, world-space channel widths, direction at confluences, native time-unit binding, shadow and snow interaction, river mouths and direct native river framebuffer matching remain open. This is a rendering preview and does not supply river crossing rules.

## Reproduce

Set `MERCATOR_RIVER_STUDY=1`, `MERCATOR_RIVER_MATERIAL=1` and `MERCATOR_PARITY_SIZE=960x540`. Run the existing `--eu4-map-parity ASSETS EU4_ROOT OUTPUT` entry point. It records the Seine near Paris and Rhine near Mainz at maximum zoom, with no rivers, with the legacy stroke, with the new material at two matched background phases and during motion. `river-study.tsv` reports initialization, submission time, timed GPU draws and peak working set. The camera and 11 November 1444 calendar are fixed. CTest's `mercator_gpu_river_material` checks same-phase determinism, material coverage and motion confined to the existing geometry after accounting for background wave motion.

## Local results

| Fixed camera at zoom 45 | Pixels changed from stroke | Pixels changed by river motion | Legacy GPU draw | Textured GPU draw |
| --- | ---: | ---: | ---: | ---: |
| Seine | 18,623 | 13,395 | 0.0820 ms | 0.0838 ms |
| Rhine | 18,678 | 13,276 | 0.0851 ms | 0.0883 ms |

The timed draws cover the complete 960×540 frame with models and borders hidden. Each timing averages six warmed draws. The textured figure is the median across twelve visual phases. The Radeon RX 9070 GRE run imported the scenario in 1.69 s, reached the preview in 2.24 s and recorded a 231.1 MiB process peak working set. The distance grid uses two bytes per raster cell while assembling river segments and is released after batching. With the feature disabled, all 38 default 1920×1080 parity images matched the preceding checkpoint byte for byte.

## Default river strokes (live Baltic view, 2026-11-26)

The default stroke renderer was compared with the registered live EU4 Baltic view (3440×1440, 1.55 px per map texel).
There, EU4's rivers are smooth grey curves. Small rivers (raster codes 3–5) are about 2 px wide and partly translucent
over the political colour; large rivers (codes 6–11) are about 3 px wide and nearly opaque. Mercator drew them as
raster staircases, sized in screen pixels (0.7 px wide in this view) and faded by zoom to about 9% opacity, so they were
effectively missing. The changes:

- **Geometry.** River segments are smoothed with the same capped Taubin pass as the vectorized borders (up to 0.9 texel
  of movement, 12 rounds), in a separate graph so river and border points never merge.
- **Width.** Half-widths are 0.62 texel (small) and 0.95 texel (large), times the camera's pixels per texel. Below
  half a pixel the stroke keeps that width and fades in proportion. The zoom fade is gone; EU4's river shader only fades
  near a source.
- **Single blend.** Each segment is a round-capped stroke, so caps overlapped at every joint and blended twice. On wide
  rivers this showed as beads. Rivers now draw in two passes using stencil bit 2. The first pass draws fully covered
  pixels and marks them. The second adds the antialiased fringe outside the marks. The bit is cleared, and the caller's
  map-edge clip bit restored, before borders draw.
- **Colour.** Small rivers use ink (0.34, 0.33, 0.38) at 50% opacity; large rivers (0.28, 0.34, 0.385) at 80%.

`tools/map_parity/river_colour.py` finds, near each projected river cell, the least saturated pixel and reports the median
by raster code. The figures are median RGB with saturation (max − min) in brackets, measured after scene grading.

| Raster code | EU4 | Before | After |
| --- | --- | --- | --- |
| 3 (n = 3700) | (88, 71, 72) [14] | not visible | (87, 74, 73) [17] |
| 4 (n = 1268) | (85, 74, 75) [10] | not visible | (87, 75, 76) [14] |
| 6 (n = 280) | (79, 80, 79) [10] | not visible | (78, 78, 78) [1] |

Open: EU4 tapers rivers at their sources and mouths and varies width per raster code (Mercator keeps two widths).
Code 9 and above could not be measured, because the registration error far from the landmarks is larger than the river.

## Material by default (2026-11-26)

The textured material is now the default. Several fixes make it match the live view and hold together up close.

- **Opacity.** The material had also been multiplied by the flat stroke's opacity. It now uses only its riverbed alpha,
  plus the sub-pixel fade.
- **Brightness.** Decoded at mip 0, the installed textures give a riverbed core of about (50, 43, 27) and a surface core
  of about (65, 97, 128) at alpha 0.75. Run through EU4's `river.shader` formula (overlay with the autumn colour map,
  lerp by 0.8 × surface alpha, `CalculateLighting` with ambient 0.2 and intensity 1.2), they predict a river darker
  than the live frame shows. Mercator's port gave the same darker result: luma about 57 against EU4's 80. The cause is
  unidentified. The lighting constants, overlay blend, normal-map channels and texture colour space all match EU4's
  code. EU4 draws rivers with one shader at every zoom, so one gain of 1.4, calibrated in this view, is applied at
  every zoom (`MERCATOR_RIVER_GAIN` overrides it for studies).
- **Continuity up close.** Each segment shaded its own overlap past its ends, so joints showed as blocks. Four changes
  fix this:
  - The coordinate along the river is the arc length of the smoothed curve, from a shortest-path pass seeded at the
    traced sources, instead of raster step counts.
  - Each point carries the mean flow direction of its segments, interpolated along every segment.
  - Segments end nearly square, overlapping by 0.3 width plus half a pixel, so the stencil pass draws each pixel from
    one segment.
  - Coordinates in that overlap extrapolate instead of clamping.

  Sources, mouths and confluences keep round ends; they are marked by a half-length tangent.

| Raster code | EU4 | Material, before | Material, after | Stroke fallback |
| --- | --- | --- | --- | --- |
| 3 | (88, 71, 72) [14] | (55, 52, 50) [4] | (77, 74, 71) [4] | (87, 74, 74) [17] |
| 4 | (85, 74, 75) [10] | (57, 55, 53) [3] | (79, 76, 75) [4] | (87, 75, 77) [14] |
| 6 | (79, 80, 79) [10] | (57, 57, 56) [2] | (81, 80, 79) [2] | (78, 78, 78) [1] |

Small rivers are slightly less translucent with the material than in EU4 (saturation 4 against 10–14), because the
material gives both widths the same texture alpha.

No close-range EU4 reference was captured, so the close-up look is EU4's textures and shader formula with the
mid-zoom gain, checked only for continuity. A tributary's round end still shows a soft edge where it overlaps the main
channel.

## Tapered upstream ends (live Aragon/Castile view, 2026-11-27)

EU4 narrows a river to a thin line at its upstream end. This applies at `rivers.bmp` source markers (code 0) and also at plain free ends. The Manzanares above Madrid has no source pixel and ends at (2746, 1349), yet EU4 draws it thin there. At about 22 px per texel, EU4 drew it as a 2-3 px line for about 1.8 texels, reaching full width by about 3.5 texels. River mouths at the sea or a lake keep their width.

Mercator records, for each vectorised river point, its distance along the channel from the nearest free end that is not next to water. The search stops at 15 texels, and the value is packed per segment end in a vertex attribute (texels × 16, one byte). The fragment pass scales the stroke's half width by `mix(0.15, 1, smoothstep(taper/2, taper, distance))`, with `taper` = 4 texels. The textured material maps across the narrowed width. `MERCATOR_RIVER_TAPER` overrides the length for study. `MERCATOR_COAST_PROVINCE=217` centres the coast study on Madrid for the comparison.
