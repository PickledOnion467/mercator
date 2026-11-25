# Borders and coastlines

## Coverage and geography

The existing province bitmap supplies compact IDs and remains authoritative for world ownership, geographical adjacency and mouse picking. The renderer derives distant strokes from tiled marching cells. It groups sea zones, internal province borders, country borders, coastlines and lake shores separately. River geometry keeps its existing vector pass.

At four to eight viewport pixels per map texel the map crossfades from the distant border strokes to fragment contours. In a cell with two border crossings, a cubic joins the original edge midpoints. Adjacent cells use the same outward and inward chords to determine the tangent at their shared crossing. Fill and line coverage use the same signed distance field. Multi-province junctions keep their radial links, and alternating diagonal cases keep two separate corner cuts. Raster neighbors wrap horizontally. The CPU keeps the same tiled geometry as the distant fallback.

An owner and lake lookup identifies international, internal, sea and lake edges in the fragment pass. Both paths use the same pixel widths, opacities and selection style. The selected province takes priority at its own edge. The selected country's highlight follows the country's external edges and leaves internal province lines neutral. The `B` key toggles borders. Thin internal lines fade in with zoom separately from international borders.

Upstream Alice v1.2.2 documents improved province borders. Its current map code uses classified draw batches and a close-scale overlay for large raster pixels. Mercator retains the preview's indirect tile batches and implements its own continuous fill and stroke coverage. [Upstream changelog](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/v1.2.2/README.md), [upstream map drawing](https://github.com/schombert/Project-Alice/blob/main/src/map/map.cpp).

## Vanilla overview sea-zone borders

The native 1444 lobby shows faint, dark subdivision lines offshore at overview zoom. Mercator's former opacity gate suppressed its sea-zone geometry at these camera scales. Vanilla now shades the existing sea-to-sea boundary geometry with a soft dark stroke at overview scales and blends into its close-view style by zoom 5.5. Political and terrain modes share the style and the border toggle. The geometry comes from adjacent water province IDs and uses the existing indirect draw batches and horizontal wrap.

The installed `gfx/FX/border.shader` specifies diffuse and tint-mask inputs for ribbons. The installation includes numbered border pairs and `water_border.dds`, a 512×512 BC2 image. The native sea-zone draw's texture binding and emitted ribbon coordinates remain unresolved. The overview stroke is calibrated from rendered color, with the existing analytic coverage and geographical edges.

The two registered lobby crops were measured at 3440×1440, with fixed cameras and a paused world date. A source raster boundary contributed only when the pixels on either side stayed in the same respective open-water province through the sampling span. For each 20-pixel transect, subtract the linear baseline between the two measured flanks. Average residuals across all transects with the same screen axis. The six middle pixels measure center contrast in displayed luma levels. The last two columns measure mean absolute error across the complete 20-pixel mean profile.

| View | Screen axis | Transects | Native center | Previous center | Revised center | Previous profile error | Revised profile error |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Western Pacific | x | 1,660 | -2.124 | -0.332 | -2.797 | 0.783 | 0.742 |
| Western Pacific | y | 1,871 | -1.689 | -0.151 | -2.502 | 0.626 | 0.494 |
| Western Atlantic | x | 1,340 | -1.497 | -0.008 | -2.402 | 0.738 | 0.705 |
| Western Atlantic | y | 1,502 | -1.821 | -0.064 | -2.346 | 0.688 | 0.560 |

The revised line improves the mean profile in all four groups. Its center stays darker than the native line by 0.5 to 0.9 luma levels. The updated renderer retains the same coastline and province diagnostic images and all 50 CPU/GPU picking records. The installed-map regression toggles borders over West Bermuda Sea and Central Atlantic #3 and verifies that the line darkens the framebuffer while both original province IDs remain pickable.

In the ordinary 1920×1080 suite, 20 of 38 frames changed, all in political or terrain mode below zoom 5.5. Fixed overview political GPU means on the Radeon RX 9070 GRE were 1.386 to 1.581 ms in the Western Pacific and 1.439 to 1.603 ms in the Western Atlantic. Each entry is six warmed draws from one capture session.

## Close international border materials

At close zoom, the vanilla 1444 political lobby showed paired country-colored bands with dark edges around northern Italian states. Internal borders appeared as single thin lines. The installed `gfx/FX/border.shader` identifies diffuse and weighted tint samplers with repeat along the line and clamping across the line.

Mercator uses the mod-resolved `map/terrain/border7.dds` diffuse and `border7data.dds` mask. Both are 128×64 with one available level in the inspected installation. The former is BC2, and the latter is masked BGRA8. The mask has different alpha values for the two sides. Its RGB weights pick up the palette colors; the diffuse texture supplies opacity and dark edging. The shader fades in the band between eight and twelve screen pixels per texel. Both inputs are uploaded as two layers of one RGBA8 texture to use a single fragment sampler. Missing or incompatible pairs use the normal line.

The visual and asset evidence support the style choice. Actual EU4 slot selection is still unknown. Mercator uses a continuous map-space texture phase in place of exact distance along the border, and the native corner textures remain unbound. Viewport geometry and native close-zoom scale differ. Some straight sections, junctions and isolated diagonal cuts still reveal source raster geometry.

## Raster edges and the date line

In a level view of the flat map the overlay now clips vector fragments against the projected north and south raster edges. The clip uses framebuffer coordinates with the UI dock offset. The underlying map mesh and picking already end at those edges. Longitude remains periodic, so an overlay can continue across the nearby periodic map copy. Raised and tilted geometry use the existing depth tests and contour handling. Their raster-edge stroke caps still need separate verification.

The installed check selects Alaska (1810) at the northern edge and Southern Pacific #7 (1723) at the southern edge. In a 16×16 patch at each edge, the legacy caps altered two exterior pixels. The clip removes those exterior pixels and preserves every interior pixel in the paired samples. A separate raw GPU and CPU check straddles the date line at raster row 100 and returns Bay of Anadyr (1444) west of the seam and Bering Sea (1445) east of it.

Set `MERCATOR_BORDER_STUDY=1` with `MERCATOR_REFERENCE_POINTS` and `MERCATOR_SURFACE_PROBES=1`. The registered captures include borders on and off at fixed framing, a compact-to-original province and owner lookup, paired polar edge images and `map-edges.tsv`. [Camera fitting](NATIVE_REFERENCE_COMPARISONS.md#reproduce-the-captures).

## Validation

The synthetic GPU test checks curvature away from the former straight chord and an agreeing signed distance at a shared edge. It also checks selected-province and selected-country framebuffer colors on both sides of the vector-to-curve transition, clearing selection, and the actual province picked on each side. The installed test disables and restores the DDS material at the same close Marwar camera and checks that the framebuffer changes. At maximum zoom, its Liguria and Lake Superior tests verify that the stroke affects the framebuffer and that both adjacent raster provinces retain their original picking IDs.

Fixed-camera comparisons use the same Mercator views and resolutions. The native northern Italy check supplies a qualitative style reference. [Capture instructions](VISUAL_REGRESSION_TESTS.md), [benchmarks](RENDERING_BENCHMARKS.md).
