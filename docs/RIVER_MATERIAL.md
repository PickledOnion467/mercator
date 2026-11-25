# Experimental vanilla river material

Set `MERCATOR_RIVER_MATERIAL=1` when launching the vanilla EU4 world preview to use the installed river materials. The renderer falls back to its river strokes when the settings or required assets are unavailable. The province raster, hit testing, border geometry and underlying world state share their existing paths.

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
