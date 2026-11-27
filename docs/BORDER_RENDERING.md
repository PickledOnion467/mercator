# Borders and coastlines

## Coverage and geography

The existing province bitmap supplies compact IDs and remains authoritative for world ownership, geographical adjacency and mouse picking. The renderer derives distant strokes from tiled marching cells. It groups sea zones, internal province borders, country borders, coastlines and lake shores separately. River geometry keeps its existing vector pass.

At four to eight viewport pixels per map texel the map crossfades from the distant border strokes to fragment contours. In a cell with two border crossings, a cubic joins the two shared crossings. Adjacent cells use the same outward and inward chords to determine the tangent at their shared crossing. Fill and line coverage use the same signed distance field. Multi-province junctions keep their radial links, and alternating diagonal cases keep two separate corner cuts. Raster neighbors wrap horizontally. The CPU keeps the same tiled geometry as the distant fallback.

An owner and lake lookup identifies international, internal, sea and lake edges in the fragment pass. Both paths use the same pixel widths, opacities and selection style. The selected province takes priority at its own edge. The selected country's highlight follows the country's external edges and leaves internal province lines neutral. The `B` key toggles borders. Thin internal lines fade in with zoom separately from international borders.

Upstream Alice v1.2.2 documents improved province borders. Its current map code uses classified draw batches and a close-scale overlay for large raster pixels. Mercator retains the preview's indirect tile batches and implements its own continuous fill and stroke coverage. [Upstream changelog](https://github.com/schombert/Project-Alice/blob/main/docs/Devlogs/v1.2.2/README.md), [upstream map drawing](https://github.com/schombert/Project-Alice/blob/main/src/map/map.cpp).

## Subpixel coastline and country contours

The earlier cubic curves still crossed the raster faces at their exact midpoints. Along a run of horizontal and vertical steps, those fixed points preserved much of the source staircase. The preview now estimates a signed subpixel offset for each shared crossing from nearby samples of the two adjoining province IDs. Immediate samples have more influence than the outer samples. The offset is capped at 0.28125 source texels and at 0.125 texels on narrow tips and single-texel islands. Three-province joins and disconnected diagonal cuts retain their midpoint topology.

The preview texture keeps the original compact IDs in red and green and packs the two visual crossing offsets into blue and alpha. The vector pass and fragment contour use the same offsets. Close political fill and ink come from the same curved distance field. The effect fades in between 1 and 2.5 screen pixels per texel. The river pass, CPU picking and geographical adjacency continue to use their existing data. The expanded vanilla raster adds 22 MiB of GPU texture storage. The upload uses a 96-row staging strip of about 2.06 MiB.

The test matrix uses the 1444 vanilla map around Tunis, Genoa and Venice at 3 and 11 screen pixels per map texel. At 1920×1080 and 2560×1440, all 12 fixed-camera pairs changed visibly. The raw GPU province frames matched byte for byte across all 34,560,000 pixels, and all 7,800 CPU/GPU picking samples agreed. The synthetic checks cover a rounded step, a straight run, the longitude seam, a three-province join and a single-texel island. Existing raised and tilted polar edge tests still pass. The images are Mercator before-and-after captures. The precise native shape and material treatment of junctions remain unresolved.

Set `MERCATOR_CONTOUR_STUDY=1` to reproduce the paired captures and timing table. The time elapsed queries use six warmed draws per view. The smoothed views measured 0.296 to 0.917 ms on the GPU and 0.022 to 0.084 ms in CPU submission on the Radeon RX 9070 GRE. Paired GPU timings varied in both directions while a separate interactive window was running, so this run does not isolate the incremental GPU cost.

## Close border junctions

A regular contour now meets a neighboring radial junction arm with the same tangent at its shared crossing. Multi-province cells use anti-aliased sectors for political fill and feather the stroke colors where arms overlap. The highest-opacity arm still sets the combined stroke opacity. This avoids accumulating multiple overlapping strokes at the center. During the transition into the fragment contour, the junction coverage fades in with that pass. Distant vector strokes and disconnected diagonal cuts keep their existing geometry.

The synthetic OpenGL fixture verifies four-way center coverage, a two-sector edge blend and the tangent toward a three-province junction. The vanilla captures pair old and new treatment at fit-map zoom, at overview scale, and in close and maximum-zoom views near Tunis, Genoa and Venice. The fit-map and overview colors match. Across 20 paired frames at 1920×1080 and 2560×1440, all 57,600,000 raw province pixels matched and all 13,000 CPU/GPU picking samples agreed. These are comparisons between Mercator builds. Native EU4 corner materials and some angular coastline turns remain open.

Set `MERCATOR_JUNCTION_STUDY=1` to capture the paired views and `junction-study.tsv`. Each timing is the mean of six warmed frames on the Radeon RX 9070 GRE. The close views with the new joins measured 0.217 to 1.401 ms on the GPU and 0.028 to 0.096 ms in CPU submission. Paired timings varied in both directions while a separate preview window was open.

## One contour for the shore fill and stroke

The shore-layer study isolates the vector shore, the fragment shore, the combined draw, the water material and the rivers on the same vanilla camera. At six screen pixels per map texel, both strokes contributed at 27,849 sampled land-water transects. Their darkening peaks were at least two pixels apart in 1,020 samples. The median separation was zero. Near maximum zoom the vector-only isolation matched the no-stroke frame in every pixel. This identifies a localized double stroke during the handoff and a separate water-material difference at maximum zoom.

Coast and lake strokes now use the vector path below four screen pixels per map texel and the fragment path from four onward. At that boundary the fragment curve still uses the same straight crossings as the vector geometry. As zoom increases, the shore stroke follows the same signed-distance contour as the land-water fill. This removes the intermediate crossfade between displaced shoreline strokes. The single coverage value retains the previous source-over opacity for two coincident strokes. The same rule applies to the selected province and country outline when it passes over a shore. Land and sea-zone boundaries retain their existing transition.

The 3440×1440 study confirms the new frames are identical with the unused vector shore disabled at six pixels per texel. All three maximum-zoom views match the old composite exactly. The transition cases dropped from six to four draw submissions. CPU submission was 0.031 to 0.035 ms and GPU time was 0.626 to 0.825 ms across the aligned transition views on the Radeon RX 9070 GRE. The synthetic fragment test also checks the combined opacity at both endpoints and the midpoint of the former handoff. The separate water treatment still affects coastline luminance at maximum zoom. The current analysis uses paired Mercator frames, so the native EU4 shore profile remains open.

Set `MERCATOR_COAST_LAYER_STUDY=1` to reproduce the isolations and `coast-layers.tsv`. It records timings from six warmed frames per view.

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

## Vanilla political overview borders and coasts

The registered 3440×1440 lobby comparison showed dark international strokes and coastal rims in Mercator. Toggling the stroke pass at the same camera isolated the effect from the political fill, original province IDs, water and rivers. At overview zoom the stock style now uses country and coast opacities of 0.025 and 0.013. The effect tapers into the closer style over 0.72 to 2.4 viewport pixels per map texel and fades during the terrain-mode transition. Selection continues to use its own stroke styles.

Transects cross a transition between painted owners or between land and open sea. The raw province probe and the compact owner table define both classes. Each transect stays in the same class on the respective flanks. Center deficit is the average of two flanks minus the four center pixels in displayed luma levels. A negative value indicates a brighter boundary band. The overlay drop compares the on and off Mercator framebuffer at those same pixels. Native deficits include the full visible scene, so they also reflect coastal lighting and registration differences.

| View | Boundary | Axis | Transects | Native deficit | Prior deficit | Revised deficit | Prior overlay drop | Revised overlay drop |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| East Asia | country | x | 1452 | 3.02 | 32.91 | 3.92 | 33.92 | 2.74 |
| East Asia | coast | x | 890 | -6.21 | 14.00 | -6.60 | 22.68 | 0.70 |
| East Asia | country | y | 1567 | 3.95 | 31.47 | 3.29 | 32.24 | 2.46 |
| East Asia | coast | y | 766 | -9.11 | 18.62 | -5.00 | 26.11 | 0.85 |
| Caribbean | coast | x | 453 | -13.25 | 7.51 | -8.45 | 17.86 | 0.49 |
| Caribbean | coast | y | 573 | -9.59 | 7.43 | -7.24 | 15.86 | 0.38 |

The revised deficits move closer to the native reference in all sampled groups. The borders-off frames, terrain frames, label records and all 50 fitted picking records match. Caribbean coastline brightness still differs from the native capture. One warmed six-draw run measured 1.602 to 1.906 ms in East Asia and 2.523 to 1.553 ms in Caribbean on the Radeon RX 9070 GRE.

## Installed vanilla border pipeline

The EU4 1.37.5 installation declares the border and WaterFoam effects in gfx/FX/border.shader. Its include list contains constants.fxh, standardfuncsgfx.fxh, pdxmap.fxh and shadow.fxh. The desktop OpenGL variant also needs defines_glsl.fxh. The border vertex stage accepts world positions and two ribbon coordinates. It floors vertex height at the water plane and uses a camera-direction offset of 0.08 to bring the projected depth forward while preserving the projected silhouette. The texture coordinates pass through unchanged.

| Native border fragment input | Slot | Observed use |
| --- | ---: | --- |
| BorderDiffuse | 0 | Base RGB and coverage |
| BorderData | 1 | Three RGB tint weights and an alpha selector that mixes two independent tint triplets |
| BorderCornerDiffuse, BorderCornerData | 2, 3 | Declared. Neither inspected fragment entry point samples them. |
| WaterFoamDiffuse | 4 | Declared. The inspected WaterFoam fragment returns constant white. |
| FoWTexture, FoWDiffuse | 6, 7 | Discovery, visibility and animated fog |
| ShadowMap | 8 | Projected shadow factor |

Both ribbon lookups repeat along the ribbon and clamp across it. The declarations request linear magnification, minification and mip blending. The shader multiplies the along-ribbon vertex coordinate by 0.4 and passes the cross-ribbon coordinate unchanged. Each side has its own three weighted colors and opacity multiplier. A center-weighted glow can raise both RGB and output alpha. A shadow weight of 0.7 leaves 30% brightness under a fully dark shadow. Distance fog and visibility have their own contributions. Full terra incognita discards the fragment. The declared blend block composites RGB with source alpha and one minus source alpha.

The installed common/defines.lua sets NGraphics.BORDER_WIDTH to 1.5 and DRAW_DETAILED_CUTOFF to 400. The DRAW_BORDERS_CUTOFF setting of 1600 is marked unused in standard builds. The installed selection tint is RGBA (1.0, 0.8, 0.0, 1.0). These are source settings. Effective widths, ribbon and province drawing thresholds, the host's material selection for each boundary class, and the host's owner and subject tint values still require native runtime evidence. The border effect receives ready-made ribbon vertices and colors. It does not derive political ownership from pdxmap.shader or sample the province palette itself.

The DDS headers and payload sizes distinguish the following relevant resources. A 1×1 mask has its own contents and cannot be assumed to have the same tint behavior as a full-width mask.

| Installed resource | Dimensions | Encoding | Authored levels |
| --- | --- | --- | ---: |
| border7.dds | 128×64 | BC2 | 1 |
| border7data.dds | 128×64 | BGRA8 | 8 |
| border5.dds | 128×64 | BC3 | 8 |
| border5data.dds | 128×64 | BGRA8 | 8 |
| border5corner.dds and border7corner.dds | 448×64 | BC3 | 9 |
| border5cornerdata.dds and border7cornerdata.dds | 1×1 | BC3 | 1 |
| water_border.dds | 512×512 | BC2 | 1 |

The local OpenGL probe now supports fixed-size uniforms and links both installed border effects in an OpenGL 4.3 core context. A synthetic draw runs the original border fragment with controlled inputs. It tests the two tint triplets, a 50/50 mask blend, shadow, glow and terra incognita separately. In the floating-point readback, changing the mask from 0 to 1 changed alpha from 0.50 to 0.25. The shadow probe left alpha at 0.375 and multiplied RGB by 0.30. The glow probe raised alpha to 0.80. Terra incognita discarded the sample. The probe keeps the installed shader stages in memory and emits numeric results. The runtime still uses independent GLSL. [Local shader probe and reproduction](EU4_SHADER_AUDIT.md#opengl-43-proof).

## Close international border materials

At close zoom, the vanilla 1444 political lobby showed paired country-colored bands with dark edges around northern Italian states. Internal borders appeared as single thin lines. The installed `gfx/FX/border.shader` identifies diffuse and weighted tint samplers with repeat along the line and clamping across the line.

Mercator uses the mod-resolved `map/terrain/border5.dds` diffuse and `border5data.dds` mask. Both are 128×64 with eight authored levels. A live EU4 view of the Kolding–Schleswig border at about 21 px per map texel showed two country-tinted bands with black outer edges and a dark centre line, matching border5. border7's fringe produced teeth along the edges. The ribbon is a mesh, not a fragment effect. International land edges are chained into polylines that keep the province map's small bends, as EU4's do. They take only the light smoothing every border gets, and normals come from the next point each way. `MERCATOR_RIBBON_SMOOTH=n` restores n extra Taubin rounds (16 was the earlier, smoother look) for comparison. The chains are then extruded 0.72 texels either side, a width matched against the live view. The diffuse alpha gives the black edges and clear centre. `diffuse + data.r × tint` colours each band, with `data.a` choosing the side, as in border.shader. border.shader's tint is `lerp(r*T0 + g*T1 + b*T2, r*T3 + g*T4 + b*T5, data.a)`. border5data's three channels are grainy bands that take turns along the tile: blue, red and green on one side, and green, red and blue on the other. Together they run its whole length. EU4's plain country bands are continuous, so each side's three tints are taken as its owner colour, and the band carries the channels' grain. The texture repeats every 2.5 texels along the ribbon (`BORDER_TILE` 0.4 in constants.fxh, read as one tile per 2.5 texels). At 22 px per texel the grain matched EU4's Castile–Aragon border in scale. Each section is tinted by the two provinces its edge divides, read in the chain's direction. The marching cells emit every stroke with its first province on the left. Reading the raster beside the smoothed line swapped sides at stairs. The ribbon is the country border at every zoom, as in EU4. It keeps its map-space width, so from a distance it narrows with the map and its mipmaps blend into a thin owner-tinted line. The plain vector and fragment country strokes are not drawn while the ribbon is available. An ownership transfer that changes any edge's class rebuilds the whole ribbon, since its chains run across tiles. Missing or incompatible pairs keep the normal line.

Close in, EU4's province lines are a near-black line with a map-space width. Transects of the live Denmark view (registered at 21.6 px per texel) and the live Aragon view crossed four lines. The core fell to 0.32-0.38 of the land's luma, for example core RGB (24, 11, 15) over (58, 37, 43). The full width at half depth was 3.3-4.0 px; the Nordjylland median was 3.5 px. Mercator blends the province ink to near-black at 0.70 opacity from 2 to 6 px per texel, as the shore line does, still scaled by the internal-line fade. It holds the half width at no less than 0.135 texels. Measured with the same transects at the same camera, Mercator's Nordjylland line is 3.4 px wide with its core at 0.38 of the land; EU4's is 3.5 px and 0.37. On Teruel–Calatayud, Mercator measured 2.4-3.4 px (median 2.4) and 0.33, against EU4's 3.3 px and 0.38; EU4's camera scale in that view is only estimated.

EU4 also draws state borders (the `draw_state_borders` setting, on in the user's install): where two provinces of the same owner lie in different `map/area.txt` areas. A live view of Aragon and Valencia at about 22 px per map texel showed them as a soft dark band, about 13 px (0.6 texels) wide at half depth. The band is flat for its middle 8 px, where the land falls from about 48 to 14 luma, a near-black ink at about 0.7. Province lines in the same view were about 3 px wide. EU4's state lines keep the province map's wiggle, with a small bend about every texel. Mercator chains those edges into strips 0.5 texels either side. It skips the ribbon's extra smoothing, keeping only the light pass every border gets, and takes normals from the next point each way. The strips are shaded by distance from the border: full depth to 0.17 texels, falling to none at 0.42, at 0.7 near-black. They fade in from 1 to 2 px per texel. The importer records each land province's area in the catalog. An ownership change rebuilds the strips with the ribbon, and also when a province gains or loses its owner. In the vanilla Troyes fixture, the transfer turns Troyes–Auxerrois (Champagne and West Burgundy areas) into a state border, which the test expects.

The vanilla loader verifies eight diffuse and eight mask levels (border5). The study below was made with border7. A 1444 A/B study at 1920×1080 and 3440×1440 compared forced level zero with authored filtering on the same textures. The fit-map and overview frames matched. Close and maximum-zoom views near Marwar, Genoa and Venice showed less mottling along the tint band. All 15,860 CPU/GPU picking samples agreed and the raw province frames were identical. Set `MERCATOR_BORDER_MIPS_STUDY=1` to repeat the comparison. The filtered close and maximum-zoom samples measured 0.252 to 1.652 ms GPU and 0.028 to 0.038 ms CPU submission on the Radeon RX 9070 GRE, with six warmed draws per view. These are Mercator measurements. Matched native zoom profiles and the engine's ribbon coordinates remain open.

The EU4 preview draws political fill and close fragment strokes in the map mesh pass. Mercator's tiled vector borders run afterward with complementary strength from four to eight screen pixels per map texel. The original Alice game border pass is absent in this preview. At maximum zoom the tiled border draw has zero strength, while the water material still places a height-driven shoreline band independently of the province contour. This separates the architectural possibilities for the stacked coastline appearance. Its visible contributions still need isolated captures.

The visual and asset evidence support the style choice. Actual EU4 slot selection is still unknown. Mercator uses a continuous map-space texture phase. Native host arclength and any separate corner draw remain unverified. Viewport geometry and native close-zoom scale differ. Some straight sections, junctions and isolated diagonal cuts still reveal source raster geometry.

## Raster edges and the date line

In a level view, the vector overlay clips against the projected north and south raster edges in framebuffer coordinates, including the UI dock offset. A raised or tilted view uses the terrain draw to write stencil coverage when a polar edge is in view. The vector border and river passes test that coverage, including at the nearby periodic copy. The Windows framebuffer and capture framebuffer both provide stencil. A framebuffer without stencil retains depth testing for the raised or tilted overlay. Province picking continues to use the original raster.

The vanilla fixtures select Alaska (1810) at the northern edge and Southern Pacific #7 (1723) at the southern edge. They use the GPU province raster to classify the pixels in each 16×16 sample as inside or outside the projected map. At 960×402, the flat, raised, and two tilted views together had 31 stray exterior pixels before clipping and zero after clipping. The two tested pitches were 2.00° and 9.64°. Tests at 1920×1080, 2560×1440, and 3440×1440 also found zero exterior pixels after clipping. Every sampled interior pixel matched the unclipped draw. The CPU and GPU picking checks across the date line at raster row 105 returned Bay of Anadyr (1444) west of the seam and Bering Sea (1445) east of it in both flat and tilted views.

At 1920×1080, stencil raised GPU time by 0.020 to 0.028 ms across the six raised or tilted polar captures on the Radeon RX 9070 GRE, using six warmed draws per view. At 3440×1440 the increase was 0.029 to 0.072 ms. All 38 ordinary 1920×1080 parity framebuffers matched the previous build byte for byte.

Set `MERCATOR_MAP_EDGE_STUDY=1` for the paired polar views, date-line checks and `map-edges.tsv`. The broader `MERCATOR_BORDER_STUDY=1` with `MERCATOR_REFERENCE_POINTS` and `MERCATOR_SURFACE_PROBES=1` also captures registered borders on and off and includes the compact-to-original province and owner lookup. [Camera fitting](NATIVE_REFERENCE_COMPARISONS.md#reproduce-the-captures).

## Live political ownership

The preview accepts compact province, owner and controller IDs on the render thread. The province raster and geographic segments stay fixed. Land segments retain both province IDs. A contiguous reverse index links those IDs to their tiles. When a transfer changes the internal or international classification, the renderer repartitions the affected tile's existing land segments and uploads that tile's contiguous vertex-buffer range. Internal borders are still drawn before international borders. The fragment contour and country highlight read the same current owner lookup. Water and impassable land keep their imported classifications.

A transfer updates the political and Countries mode entries, the occupation entry and the selected-province panel. A controller-only update changes the occupation palette without uploading geometry. A country recolor updates affected province and occupation palette entries. Label routes for the former and new owners are refreshed on the next draw with captions. The route builder scans its coarse grid for the two changed owners and retains existing routes for other countries. The following stationary draw reuses the layout. These are preview-state updates. The SDK snapshot, simulation save, subject rules and country lifecycle remain separate work.

The vanilla fixture temporarily transfers Troyes (4390) from France to Burgundy. In the original snapshot it shares an internal border with Champagne (186) and an international border with Auxerrois (4392). Both switch classes in the test, at 3 pixels per texel and in the close fragment pass. Each neighbor keeps its original picking ID. The test also verifies the selected-country outline, political fill, a temporary country recolor, controller-only occupation, removal of the political fill on unowned land, the province panel and label coverage. A synthetic same-color fixture isolates the vector line change from the political fill.

The transfer uploaded one tile containing 3,357 land segments, or 40,284 bytes. The retained geometry and tile index took 3,810,368 bytes in the tested build, including the update scratch buffer. One measured transfer with the province panel visible took 6.26 ms on the CPU. The first draw with refreshed labels took 6.02 ms. In one 1920×1080 run, all 38 ordinary framebuffers matched the previous build byte for byte. The median CPU submit time across those views was 0.158 ms before and 0.147 ms after. Median GPU time was 0.336 ms before and 0.360 ms after. The frame timings are single-run measurements on a Radeon RX 9070 GRE. A separate interactive preview was running during the measurements.

Set `MERCATOR_OWNERSHIP_CAPTURE=1` on the vanilla verification command to save the fixed-camera before-and-after frames and the measured stroke and highlight differences.

## Validation

The synthetic GPU test checks curvature away from the former straight chord and an agreeing signed distance at a shared edge. It also checks selected-province and selected-country framebuffer colors on both sides of the vector-to-curve transition, clearing selection, and the actual province picked on each side. The installed test disables and restores the DDS material at the same close Marwar camera and checks that the framebuffer changes. At maximum zoom, its Liguria and Lake Superior tests verify that the stroke affects the framebuffer and that both adjacent raster provinces retain their original picking IDs.

Fixed-camera comparisons use the same Mercator views and resolutions. The native northern Italy check supplies a qualitative style reference. [Capture instructions](VISUAL_REGRESSION_TESTS.md), [benchmarks](RENDERING_BENCHMARKS.md).

## Mid-zoom political borders (live Baltic view)

The lobby-scale calibration above left the intermediate zoom unmeasured. A live 11 November 1444 France
campaign was captured off-screen at 3440×1440 looking at the Baltic and Muscovy, about 1.55 viewport pixels
per map texel. Four landmarks (Gotland and Bornholm island centroids, Lakes Ladoga and Onega) are in
`tools/eu4_baltic_landmarks.tsv`; the fitter placed Mercator's overhead camera at zoom 2.276 with
4.07 px RMS (6.37 px max, Bornholm).

`tools/map_parity/border_transects.py` takes every horizontal source-raster boundary in map window
x 2900–3500, y 250–800 with four clean texels on both sides, classes it as sea-zone, internal province,
country (different 1444 owners from province history) or coast, projects it into both images with each
image's affine landmark fit, and records the darkest luma within ±8 px against 5-px flanks at ±10–14 px.
Control samples 12 texels inside a province give each image's texture noise floor (EU4 11.6, Mercator 5.6),
which is subtracted. Median net depth in luma levels:

| Boundary | Samples | EU4 | Mercator before | Mercator after |
| --- | ---: | ---: | ---: | ---: |
| Sea-zone | 359 | 8.9 (3 px) | 2.2 (3 px) | 8.8 (3 px) |
| Internal province | 3,416 | 15.5 | 14.8 | 14.7 |
| Country | 2,410 | 16.1 | 35.6 | 19.0 |
| Coast | 1,557 | 6.4 | 17.6 | 12.5 |

The vanilla overview taper now reaches the close country style at 5.4 instead of 2.4 px/texel and the close
coast style at 5.8; the lobby endpoint values are unchanged. Sea-zone lines keep a 0.10 opacity floor and a
0.9 px radius from zoom 2.5 into the close style, instead of 0.07 at 0.45 px. Most of the remaining coast
difference is not the stroke: changing the coast taper moved it by under 1 level. EU4 shows a pale coastal
band where Mercator's shore reads darker. Internal province lines match in median contrast, but EU4's are
visibly thinner and blacker at the core. EU4's political view also draws rivers, which Mercator's does not.
Only one view and zoom informed this calibration.

## Vectorized distant borders

The distant stroke pass joins the midpoints of marching-cell edges, so every boundary followed the raster
staircase below the contour transition. `preview_boundaries::vectorize` now treats internal province,
country, sea-zone, coast and lake segments as one graph after the tiles are built. Points with exactly two
distinct neighbours are smoothed with eight Taubin passes (λ 0.5, μ −0.53, which avoids shrinking closed
boundaries). Junctions, chain ends and raster-wrap ends stay fixed, and each point stays within 0.75 texels
of its raster position. The result is stored in eighth-texel units in the same 16-bit segment format, and
the vertex shader draws border points directly instead of applying the raster crossing offsets. Rivers keep
their half-texel cell geometry. Ownership changes still repartition the same smoothed land segments, so
country and province strokes share one geometry.

In the registered Baltic view the sea-zone and province lines lose their stair steps while keeping their
measured contrast (sea-zone 8.8, province 14.9, country 18.8 net luma levels against EU4's 8.9, 15.5 and
16.1). The political fill edge is unchanged: the fragment contour still governs it from 1 to 2.5 px/texel.
Between 4 and 8 px/texel the vector strokes crossfade into that fragment contour, which keeps the raster
crossing offsets, so the two curves can differ by up to 0.75 texels during the handoff.

From 2 to 3 px/texel the country stroke is now held at least 15% more opaque than the province stroke, so
international edges stay heavier than internal ones closer in, as in EU4's close views. The Baltic
calibration point (1.55 px/texel) is below that range.

## Close-zoom shore outline

Close in, EU4 outlines every coast and lake shore with a thin near-black line. In a live view of Denmark at about
21 px per map texel, four shore transects (Fyn, Sjælland, Jutland) fell from about 48 to 16–20 luma over about
4 px at half depth. That is a near-black ink keeping about a third of the background at its centre.

The coast and lake strokes now blend from their previous teal ink to a near-black ink, (0.02, 0.02, 0.03) at
0.76 opacity, between 2 and 6 px per map texel, ahead of the existing overview tapers. Their half-width is at
least 0.095 map texels, so the line keeps a width in map space: 2 px each side at 21 px per texel, under 1 px at
overview scales. At 16.5 px per texel, Mercator's transects through Fyn's shores keep 30–35% of the flank
luma over 3–4 px, against EU4's 33–40%.

`MERCATOR_COAST_STUDY=1` with `--eu4-map-parity` writes Fyn at zooms 8, 12, 16 and 22 to `coast-<zoom>.bmp`, with
each frame's pixels per texel in `coast-study.tsv`.

### Offset onto the water

EU4's shore line is not on the land edge but out on the water, with open water between it and the land colour.
Colour transects of the live Denmark view (about 21 px per texel) put the line's centre 8–10 px from the first
land-coloured pixel, 0.38–0.48 map texels, with 5–7 px of water between them.

The line is shaped in three steps after the border graph is vectorised:
1. Each coast and lake chain is smoothed: 24 Taubin rounds, with each point staying within 0.35 texels of the
   traced edge. This lets its normals follow the coast's shape rather than the raster's half-texel steps.
2. Every point moves 0.4 texels along its smoothed normal, toward the water side read from the province raster
   0.5 texels to each side. A point whose side is ambiguous, in a one-texel strait, follows its neighbours.
3. A light final pass (4 rounds, 0.15 texels) evens the offset curve.

The fragment contour can only reach the 2×2 texel cell a shore crosses, so it no
longer strokes shores. The tiled vector path draws them at every zoom, in the same two stencil passes as rivers,
so overlapping segment ends blend once instead of darkening into beads.

At 16.5 px per texel the Mercator line's centre lies 7.5 px (0.45 texels) off the land, with 5 px of water
between, and the line is 3–4 px wide.

The selection outline still follows the coast segments, so along a shore it now sits on the offset line too.

### The heightmap coast

A registered comparison with the live Denmark view showed EU4's sea coast is not the province map's edge. Islands
were matched by centroid, which an inset does not move: 10 islands, affine fit, 1.3–5 px residual. EU4's
land colour ends about 13 px (0.65 texels) inside Mercator's province-map coast. Its outline keeps a steady
distance from that colour edge: ±3–4 px per island, against ±6–9 px from the province edge.

EU4's terrain is clipped where its heightmap meets the water plane (`pdxmap.shader`, `WATER_HEIGHT`). In the
heightmap every sea texel is 94 or lower, and the coastal land texels have a median of 95. So EU4's coast is the
sea-level contour of the heightmap, which runs inside the coastal land texels.

Mercator now does the same for sea coasts:
- **Land clip:** the map shader smooths the heightmap (bilinear taps on a 3×3 grid, weights 1-2-1, in floating
  point). Land below height 93.8 shows the neighbouring sea, with an antialiased edge. This also hides islets
  that lie wholly under the water, as EU4 does.
- **Outline:** the border builder traces the same smoothed field at the same level by marching squares, in
  cells within two texels of a sea province. This replaces the province-map sea coast. The chain is smoothed and
  moved 0.45 texels downhill, onto the water, so open water shows between the land and the line. It is drawn by
  the tiled vector pass at every zoom.
- **Lakes:** they keep the province-map shore with its 0.4 texel offset.

`MERCATOR_COAST_LEVEL`, `MERCATOR_COAST_OFFSET` and `MERCATOR_COAST_SPREAD` override the shader's level, offset
and smoothing spread for calibration. The traced outline uses the level set at start-up.
`tools/map_parity/coast_islands.py` registers a live frame by island centroids and compares land and line radii;
`coast_path.py` is the earlier mask-based version.

The level was chosen against the live view: 94.7, 94.3, 94.0, 93.7, 93.8 and 93.4 were each compared by eye at
the registered scale.
- **94.7:** Langeland was a small blob and Ærø was missing.
- **94.0:** Langeland and Ærø appeared, still smaller than EU4's.
- **93.7:** Sjælland's southern coast ran into the island below it, where EU4 keeps open water between them.
- **93.4:** coasts merged and the lines broke.
- **93.8:** sizes Langeland, Ærø and Fyn like EU4's and keeps every coast apart.

### Correction: the province map's shapes, with a colour inset

Compared island by island, the heightmap coast distorts EU4's shapes. Samsø's eastern prong rounds away into a
triangle, while EU4 keeps the province map's outline. The 13 px "inset" measured above is EU4's land colour
stopping short of its coast, not a different coastline. The heightmap coast is therefore off (`use_height_coast`
in `world_preview_win.cpp`, kept for study).

Sea coasts are now drawn like this:
- **Shape:** the province map's coast, with the outline traced from it as before. Sea-coast chains are smoothed
  lightly, 10 rounds with points staying within 0.2 texels, so the outline follows bays and prongs. It sits 0.05
  texels out on the water.
- **Colour:** in the map shader the land colour fades in between 0.19 and 0.45 texels inside the coast
  (`shore_inset` 0.32 ± 0.13, at least the antialiasing width). Open water shows inside the outline, as in EU4.
- **Override:** `MERCATOR_SHORE_INSET` sets the inset for calibration.

Side by side at the registered scale, Fyn, Sjælland, Samsø, Ærø and Langeland keep EU4's shapes. Fyn's outline
is within about 3 px of EU4's width. Lakes keep their earlier shore.

## Strait crossings

EU4 marks its sea crossings with red dashes (`strait.shader` with `map/terrain/strait.dds`, a white texture with
the dash in its alpha, tinted per vertex). Mercator reads the crossings from `map/adjacencies.csv` (the file named
by `default.map`), using only rows of type `sea`. A row's start and stop points are the crossing's ends, in map
pixels with y up. For example, Sjælland–Fyn's are 5 texels apart, matching the length of EU4's dashes. Rows
without them (`-1`) join the two provinces' closest coastal texels.

The tiled border program draws them as a dashed pass. The dashes measured on EU4's Fyn–Sjælland crossing at about
20.5 px per texel were 18 px long, every 25.5 px, and 14 px wide. That is 0.88, 1.24 and 0.68 texels, in a deep
red (150, 45, 55) at 0.8 opacity. Square ends, drawn with the border toggle.

`MERCATOR_COAST_STUDY=2` captures the coast study with country and province names on.
