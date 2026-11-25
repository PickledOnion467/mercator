# Borders and coastlines

## Coverage and geography

The existing province bitmap supplies compact IDs and remains authoritative for world ownership, geographical adjacency and mouse picking. The renderer derives distant strokes from tiled marching cells. It groups sea zones, internal province borders, country borders, coastlines and lake shores separately. River geometry keeps its existing vector pass.

At four to eight viewport pixels per map texel the map crossfades from the distant border strokes to fragment contours. In a cell with two border crossings, a cubic joins the original edge midpoints. Adjacent cells use the same outward and inward chords to determine the tangent at their shared crossing. Fill and line coverage use the same signed distance field. Multi-province junctions keep their radial links, and alternating diagonal cases keep two separate corner cuts. Raster neighbors wrap horizontally. The CPU keeps the same tiled geometry as the distant fallback.

An owner and lake lookup identifies international, internal, sea and lake edges in the fragment pass. Both paths use the same pixel widths, opacities and selection style. The selected province takes priority at its own edge. The selected country's highlight follows the country's external edges and leaves internal province lines neutral. The `B` key toggles borders. Thin internal lines fade in with zoom separately from international borders.

Upstream Alice v1.2.2 documents improved province borders. Its current map code uses classified draw batches and a close-scale overlay for large raster pixels. Mercator retains the preview's indirect tile batches and implements its own continuous fill and stroke coverage. [Upstream changelog](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/v1.2.2/README.md), [upstream map drawing](https://github.com/schombert/Project-Alice/blob/main/src/map/map.cpp).

## Close international border materials

At close zoom, the vanilla 1444 political lobby showed paired country-colored bands with dark edges around northern Italian states. Internal borders appeared as single thin lines. The installed `gfx/FX/border.shader` identifies diffuse and weighted tint samplers with repeat along the line and clamping across the line.

Mercator uses the mod-resolved `map/terrain/border7.dds` diffuse and `border7data.dds` mask. Both are 128×64 with one available level in the inspected installation. The former is BC2, and the latter is masked BGRA8. The mask has different alpha values for the two sides. Its RGB weights pick up the palette colors; the diffuse texture supplies opacity and dark edging. The shader fades in the band between eight and twelve screen pixels per texel. Both inputs are uploaded as two layers of one RGBA8 texture to use a single fragment sampler. Missing or incompatible pairs use the normal line.

The visual and asset evidence support the style choice. Actual EU4 slot selection is still unknown. Mercator uses a continuous map-space texture phase in place of exact distance along the border, and the native corner textures remain unbound. Viewport geometry and native close-zoom scale differ. Some straight sections, junctions and isolated diagonal cuts still reveal source raster geometry.

## Validation

The synthetic GPU test checks curvature away from the former straight chord and an agreeing signed distance at a shared edge. It also checks selected-province and selected-country framebuffer colors on both sides of the vector-to-curve transition, clearing selection, and the actual province picked on each side. The installed test disables and restores the DDS material at the same close Marwar camera and checks that the framebuffer changes. At maximum zoom, its Liguria and Lake Superior tests verify that the stroke affects the framebuffer and that both adjacent raster provinces retain their original picking IDs.

Fixed-camera comparisons use the same Mercator views and resolutions. The native northern Italy check supplies a qualitative style reference. [Capture instructions](VISUAL_REGRESSION_TESTS.md), [benchmarks](RENDERING_BENCHMARKS.md).
