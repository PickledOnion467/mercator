# Country label rendering

Mercator uses 11 November 1444 ownership, the original province bitmap and the loaded country names. Press `N` to toggle names. Country selection changes fit priority. The same ownership and collision tests apply to the selected country.

## Installed font

`gfx/fonts/Mapfont.fnt` is a single-page BMFont text descriptor for bold Trajan Pro. The inspected installation has a 100-unit line height, 78-unit baseline, 218 glyph records and 3,789 kerning pairs. `Mapfont.dds` is a 1024×1024 32-bit atlas with 11 authored mip levels. Its alpha channel encodes antialiased glyph coverage, including the subtle baked outline. The stock shader in `gfx/FX/mapname.shader` samples the atlas and applies distance fog. Mercator blends the installed atlas color and alpha through its own GLSL program.

The loader applies atlas advances and kerning to uppercase localized names, and nothing more: every routine of EU4's bitmap font that applies kerning advances by xadvance x scale plus kerning only (FUN_14159e510, FUN_14159da60, FUN_14159c600 and the others listed in UI_DAYZERO_FINDINGS.md), so the former fixed extra tracking of line height / 13 was dropped. Alpha readback at initialization trims transparent padding from glyph bounds while preserving the advance. The original atlas covers ANSI characters. Missing characters use the question glyph. If the descriptor or atlas fails to load, a Windows font generates a fallback atlas for straight labels.

## Glyph atlas sampling

The vanilla `DiffuseTexture` sampler in the installed `gfx/FX/mapname.shader` uses linear filtering within and between mip levels with a minus-one LOD bias and clamped UVs. The generic DDS uploader had selected a single nearest mip with zero bias. The vanilla label renderer now uses linear mip blending and the declared bias for its own texture. It keeps all 11 installed atlas levels. A single-level atlas uses linear filtering. The independent text shader continues to use the atlas alpha and the existing compositing path.

The fitted capture toggles mip blending and bias independently while holding the camera, layout and scene fixed. Compare each image to its labels-off frame inside the accepted label bounds. The mask includes pixels whose luma changes by at least three levels in any variant. The table aggregates selected country names from the East Asia crop. Values measure darkening relative to Mercator's own background in 8-bit luma levels. Native label rotation, placement and scene color differ, so the original screenshot serves as a visual reference.

| Viewport | Sampler | Pixels darkened by at least 20 | Mean darkening | RMS darkening |
| --- | --- | ---: | ---: | ---: |
| 3440×1440 | Nearest mip, zero bias | 2,857 | 25.272 | 39.886 |
| 3440×1440 | Linear mip blend, zero bias | 2,854 | 24.949 | 39.147 |
| 3440×1440 | Nearest mip, minus-one bias | 2,818 | 28.026 | 46.076 |
| 3440×1440 | Linear mip blend, minus-one bias | 2,824 | 27.766 | 45.547 |
| 1440×603 | Nearest mip, zero bias | 495 | 17.303 | 28.103 |
| 1440×603 | Linear mip blend, zero bias | 500 | 16.665 | 24.901 |
| 1440×603 | Nearest mip, minus-one bias | 532 | 19.947 | 36.080 |
| 1440×603 | Linear mip blend, minus-one bias | 528 | 19.024 | 33.725 |

Replaying nearest-mip sampling at zero bias reproduced both previous 3440×1440 political frames byte for byte. The installed-data comparison also preserved the label records, terrain frames, raw province diagnostics and all 50 picking records. At 1920×1080 the 38-view suite verified identical label positions and confirmed that framebuffer changes occur with captions visible.

At 3440×1440 the political draw measured 1.619 to 1.632 ms in East Asia and 1.587 to 1.634 ms in the Caribbean, averaging six warmed frames per setting on the Radeon RX 9070 GRE. Sampling updates texture state at setup. The renderer keeps the same label batches and atlas storage.

The synthetic OpenGL fixture uses different values at each authored level and a fractional footprint. It checks nearest-mip selection, linear blending, the minus-one bias, a restricted authored chain and the single-level fallback. The installed test checks that all 11 levels are present. To reproduce the scene comparison, use `MERCATOR_LABEL_SAMPLER_STUDY=1` with `MERCATOR_REFERENCE_POINTS`. The capture writes four variants, the labels-off frame and `font-sampler.tsv`. [Reference capture commands](NATIVE_REFERENCE_COMPARISONS.md#reproduce-the-captures).

## Geography and fit

- `src/extension/eu4_preview_import.hpp` prepares a compact ownership lookup from the SDK. Original raster IDs are still available at this stage. Owned passable land supplies placement input.
- `src/extension/world_preview_label_paths.hpp` downsamples the ownership raster with center and corner probes. Four-connected components wrap horizontally. A distance field measures clearance from coasts, impassable land and neighboring countries. Up to three candidate components per country are ranked by area with a bonus for a capital component.
- Within each candidate, the covariance principal axis locates opposite interior ends. A clearance-weighted A* search produces a route within the component. Corner cutting is excluded. A smoothed route is resampled by distance into a flat point array, with at most 32 points per path.
- `src/extension/world_preview_labels_win.hpp` lays each route out in map texels (see [Map-space names](#map-space-names)), fits a text size to its length, and places each glyph along the local tangent. It also tries straight placements at interior anchors. Each glyph tests a three-by-three grid using the terrain-aware picking routine. The tests exclude water, impassable land, and other countries. Overlap testing rejects nearby glyph quadrilaterals after a bounding rectangle filter.
- Label eligibility uses the estimated screen area of each connected land component and the minimum size of the actual font glyphs. Province count no longer gates entry. The area estimate applies when projection scale is uniform. At tilted views, visibility and territorial glyph checks determine the fit. Ownership queries reuse repeated screen samples within one layout. A camera change rebuilds the samples.
- Submission uses one instanced draw. The instance buffer is regenerated when the camera, viewport, DPI, terrain displacement, projection mode or selected country changes. The import retains compact path and point arrays. Component search buffers are temporary.

## Overview label placement

After the existing placement fits, the untilted flat overview checks straight baselines through the component's interior and the visible route midpoint. It traces the baseline along the owned raster and refines the first sampled edge. Horizontal baselines receive priority for small labels and nearly horizontal routes. Larger angled labels and established steep labels keep the projected direction of the territory when testing a wider baseline. The alternate reserves the same 13% length margin as the curved fit and must grow the label by at least 12.5% to replace the current fit. Each proposed glyph still passes the terrain-aware ownership and collision checks. The renderer submits the chosen placement through the existing instanced draw.

The 3440×1440 East Asia reference uses the archived vanilla 1444 lobby and the same registered Mercator camera as the font study. Native spans and headings are approximate readings of the outer strokes from the reference image. Mercator measurements use the principal axis of pixels darkened by at least 20 luma levels against the labels-off capture. The numbers characterize the overall appearance of each word. They include curvature and raster sampling.

| Label | Native span (px) | Prior span (px) | Revised span (px) | Native heading (°) | Prior heading (°) | Revised heading (°) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Mongolia | 108 | 76 | 117 | -9 | -35 | 0 |
| Korchin | 73 | 53 | 60 | -61 | -65 | -65 |
| Solon | 80 | 68 | 95 | 6 | 15 | -0 |
| Nivkh | 47 | 36 | 42 | -2 | -30 | 1 |
| Orochoni | 81 | 65 | 85 | -50 | -66 | -53 |
| Ming | 139 | 126 | 126 | -79 | -55 | -55 |
| Kham | 65 | 46 | 70 | 77 | 64 | 63 |

The two fitted comparisons preserved their country sets, raw coast and province views, and all 50 picking samples. All political framebuffer changes were inside the old or revised label bounds. Fitted manifests also record the geometric ink span and the heading from the first glyph to the last. The fixture checks that the baseline recenters on an asymmetric land strip and stops at water.

Three paired captures alternated build order. Median layout rebuilds measured 4.71 to 5.40 ms in East Asia and 4.77 to 4.75 ms in the Caribbean. The existing label buffer is reused for a stationary camera. Median GPU draw times were 1.605 to 1.582 ms in East Asia and 1.665 to 1.672 ms in the Caribbean, using six warmed frames per run on a Radeon RX 9070 GRE. In the 1920×1080 suite only the four political frames on flat overview cameras changed.

## Verification and open differences

A qualitative inspection of the installed 1444 political lobby showed black lettering with a soft outline, a wide range of sizes, visibly curved Scandinavian and steppe labels, and rotated lettering in Iberia. Some countries were repeated across separated territory. The native zoom and view were approximate. Mercator retains one label per country and may suppress a word where no tested fit is large enough. The raster probes sample each glyph rectangle. Small unsampled land or water features can fall within it.

The synthetic fixture covers a bent component, disconnected island, seam-wrapped component and deterministic rebuilding. The installed test checks visible ink in the France framebuffer, stationary-camera buffer reuse, and country containment and collision across representative tags. The capture script records accepted bounds in `labels.tsv` for visual review. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).

The 3440×1440 native lobby comparison uses two registered overview cameras for the 11 November 1444 bookmark. The previous 22-province threshold hid Mongolia, Korchin and Solon in the East Asia view. They have 21, 11 and 7 owned provinces in the snapshot. Each appears in the revised capture using the installed font. The test also verifies unselected Solon at zoom 1.45. Terrain frames and all 50 pick records matched the previous render. The country set is much fuller, while individual angles, sizes, the native fade and detached-territory repetition still differ.

| Camera | Previous labels | Revised labels | Revised layout without sample reuse (ms) | Revised layout with sample reuse (ms) | Previous GPU draw (ms) | Revised GPU draw (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Caribbean | 13 | 66 | 6.065 | 4.116 | 1.603 | 1.622 |
| East Asia | 13 | 69 | 5.784 | 4.571 | 1.581 | 1.614 |

Layout timings measure one rebuild. Across 14 ordinary 1920×1080 cameras with names enabled the median was 0.597 ms before and 1.416 ms after. Stationary draws reuse the generated label buffer. GPU timings average six warmed draws on a Radeon RX 9070 GRE. Fitted captures write `reference-labels.tsv` with tags, owned province counts, turns and pixel bounds.

Future ownership changes will require rebuilding affected label routes and invalidating the cached layout. Native label repetition, exact zoom fades, variable tracking and additional writing systems remain open. The layout uses independently implemented geometry and the locally installed font inputs.

## Map-space names (2026-11-26)

EU4 builds each country name once, as a mesh with world positions. `gfx/FX/mapname.shader` projects it with the map
camera and changes only its opacity. A name therefore keeps its size on the map while zooming: it grows on screen as
the camera closes in. Mercator had refitted every name in screen pixels at each camera change, between 10 px and 4.6%
of the viewport height. Names shrank relative to the map when zooming in, and could jump to another position.

- **Layout once, in map texels.** The layout is computed in map texels against the ownership raster. It runs again only
  when territory, visibility or the font changes (`layout_generation` counts these). Each camera change only projects
  the stored glyph quads. Each glyph is projected about its centre as a parallelogram, with terrain relief.
- **Sizes.** Line heights run from 6.5 to 160 texels, measured in the registered live Baltic view at 1.55 px per
  texel. Mapfont capitals are 0.6 of its 100-unit line, and the smallest EU4 name there (Rostov) has 6 px capitals.
  Curved fits try 1 to 0.5 of the ideal size at five positions along the route.
- **Eligibility.** `NGraphics.MIN_PROVINCES_FOR_NAME_ON_MAP = 2` applies: one-province countries get no name.
- **Overhang.** As in EU4, where Novgorod's name crosses Ladoga and Onega, a glyph may leave two of its nine samples
  off the country's land. Its centre must stay on it.
- **Fade.** The installed data gives no distance for country names. They fade out between 500 and 350 texels of camera
  distance, borrowing `PROVINCE_NAME_DRAW_DISTANCE = 500`. This is an assumption; no close-range EU4 reference was
  captured.

The two 1920×1080 Europe cameras (zoom 2.15 and 4, same centre) show the result. Every name present in both has its
on-screen line height scaled by 1.86 between them, the zoom ratio: for example Castile 28.0 → 52.2 px, Bohemia 15.7 →
29.2 px.

The installed containment test now applies the same rule: a glyph's centre on the owner's land, at most two of nine
samples off it, and one pixel of tolerance for screen rounding. Small names are checked at the first tested zoom where
they reach 10 px. Byzantium and Mainz were dropped from its tag list. Their 1444 lands are split into small pieces with
no fit at EU4's minimum size, and what EU4 shows for them is unverified. Hungary was added.

### Names along their territory

The overview placement's preference for horizontal baselines is no longer applied in map space. Names keep the
direction of their route, or of a wider straight chord along that direction. The registered Baltic view below compares
headings in degrees (positive runs down to the right) and ink spans in pixels. EU4's are read from its frame, whose
tilted camera foreshortens the vertical slightly.

| Name | EU4 heading | Horizontal preference | Along territory | EU4 span | Span now |
| --- | ---: | ---: | ---: | ---: | ---: |
| Lithuania | 28 | 0 | 30 | 318 | 409 |
| Kazan | -20 | 0 | -17 | 234 | 258 |
| Great Horde | 66 | 0 | 56 | 250 | 284 |
| Perm | 21 | 0 | 24 | 190 | 272 |
| Hungary | 12 | 0 | 9 | 184 | 111 |
| Ottomans | 17 | 5 | 5 | 272 | 259 |
| Poland | 28 | 30 | 30 | 226 | 182 |
| Crimea | -24 | -25 | -25 | 120 | 167 |
| Sweden | -52 | -45 | -45 | 370 | 301 |
| Norway | -40 | -44 | -44 | 262 | 181 |
| Muscovy | -18 | 0 | -33 | 230 | 276 |
| Novgorod | 0 | 0 | -33 | 310 | 244 |

Open: Novgorod and Muscovy now follow the diagonal main axis of their land, where EU4 keeps them nearly level.
Individual sizes still differ by up to about 40% either way, with no common scale. EU4's letter spacing varies with the
territory (Tver's letters are spread wide): EU4 lays country names out per territory through the same routine as province names (FUN_1410a9be0 -> FUN_140fd7140 -> FUN_140fd5b70), which inserts 1-19 spaces after every letter when the area bound is the smaller; Mercator's country layout does not yet do this.

### Name curves

Bow is the sagitta (the arc's furthest point from the straight line between its ends) divided by that line's length.
Negative values arch upward. In the live Baltic view, every EU4 name sits on one smooth arc. A single quadratic
fits its letter centres to within 1–4 px, with bows between about −0.08 and +0.07. Mercator's names followed a
smoothed A* route, which could bend more than once. Name curves now work as follows:

- **Territory arc.** Each territory first offers an arc: a quadratic v = a u² + b u + c in its principal-axis frame,
  least-squares over its cells weighted by distance from the edge. The arc runs between the 6th and 94th percentiles
  of the cells along the axis, with its bow capped at 0.085, the strongest measured (Kazan, 0.083). It is used when at
  least 80% of it lies on the country's land or its lakes.
- **Route fallback.** Horseshoe territories (Sweden with Finland, Norway) fall back to the route. The stretch under the
  name is still replaced by its own least-squares quadratic, so every name sits on a single arc.
- **Level names.** A territory less than 1.25 times as long as it is wide gets a level axis; EU4 sets Novgorod
  (elongation 1.05) level.
- **Lakes.** Lake water does not count against a glyph or an arc, as EU4 writes Novgorod across Ladoga and Onega.
- **Which territory.** A country's largest territory is preferred, without a bonus for the capital's; EU4 names the
  Ottomans on Anatolia, not around Edirne.
- **Straight chords.** Map-space names are no longer replaced by a straight chord.

A name whose letters were spread to keep its span (smaller letters, wider spacing) was tried and dropped: it made
names shorter than EU4's (Lithuania 147 against 259 px). Plain sizing on the arc matched better.

EU4's figures come from its frame, using thick dark-ink components (`tools/map_parity/name_letters.py`). They are
approximate, since letters can split into several components. Mercator's come from exact glyph centres, which the
fitted capture now writes to `reference-glyphs.tsv` (`tools/map_parity/glyph_arcs.py`). Headings are in degrees;
lengths are the distance between the first and last letter, in pixels.

| Name | EU4 bow | Mercator bow | EU4 heading | Mercator heading | EU4 length | Mercator length |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Kazan | −0.083 | −0.060 | −13 | −10 | 205 | 223 |
| Lithuania | −0.036 | −0.064 | 23 | 36 | 259 | 255 |
| Perm | −0.035 | −0.055 | 18 | 21 | 164 | 159 |
| Ottomans | +0.070 | +0.039 | 13 | 8 | 249 | 175 |
| Sweden | +0.022 | −0.067 | −55 | −57 | 302 | 291 |
| Muscovy | −0.077 | −0.008 | −13 | −24 | 198 | 169 |
| Novgorod | −0.066 | 0.000 | −1 | −65 | 284 | 186 |
| Norway | +0.032 | 0.000 | −39 | −30 | 208 | 105 |

Great Horde (−0.062 at 62°) and Crimea (−0.065 at −37°) also arch, as EU4's do, but their EU4 letters could not be
separated from borders for measurement.

Open, so the curves are not at exact parity:
- **Novgorod.** Its level arc crosses other countries' land at letter centres, so it falls back to a straight diagonal.
  EU4 sets it level across the north.
- **Norway.** Its thin coast holds no arc, so it falls back to a straight, short name.
- **Sweden.** It bows the opposite way to EU4.
- **Muscovy and Ottomans.** Both are shorter than in EU4.
- **The algorithm itself.** EU4's placement code is not available. This model was inferred from one registered view
  and should be checked against more.

### Names across water

EU4 writes names across water: Novgorod over Ladoga and Onega, Sweden over the Gulf of Bothnia, and Ottomans from the
Balkans over the Aegean into Anatolia. Mercator's names now work the same way:

- **Water is neutral.** Sea and lake water no longer count against a name's arc or its letters.
- **Arcs stay on land.** A territory arc is kept when 80% of its land samples are the country's own and the country's
  land holds at least 40% of the arc.
- **Letters stay on land.** At least 60% of a name's letter centres must stand on the country's own land, so it
  crosses a gulf without drifting out to sea.
- **Straight names.** A straight placement in map space may not touch water at all. Names too long for their land are
  left out, as EU4 leaves out the Papal State's.
- **Capital's territory.** The capital's territory is preferred again. The Ottoman arc now spans its land across the
  Aegean, as EU4's does. EU4 writes Byzantium on Constantinople's strip rather than the Morea.

| Name | EU4 bow | Mercator bow | EU4 heading | Mercator heading | EU4 length | Mercator length |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Novgorod | −0.066 | −0.066 | −1 | 1 | 284 | 285 |
| Ottomans | +0.070 | +0.066 | 13 | 12 | 249 | 289 |
| Sweden | +0.022 | −0.028 | −55 | −45 | 302 | 335 |
| Kazan | −0.083 | −0.060 | −13 | −10 | 205 | 223 |
| Lithuania | −0.036 | −0.064 | 23 | 36 | 259 | 255 |
| Perm | −0.035 | −0.055 | 18 | 21 | 164 | 159 |
| Norway | +0.032 | −0.065 | −39 | −54 | 208 | 318 |
| Muscovy | −0.077 | −0.008 | −13 | −24 | 198 | 169 |

Open:
- **Norway** runs up its long northern coast; EU4 sets it on the wider south.
- **Muscovy** is nearly straight; EU4's arches.
- **Byzantium**, whose Constantinople strip is narrow, gets no name. EU4 fits a small one there.

## Province names (2026-11-26)

Close in, EU4 shows each province's name. `NGraphics.PROVINCE_NAME_DRAW_DISTANCE = 500` removes them beyond that
camera distance. Mercator now draws them as a second map-space layer with the same Mapfont atlas, program and
per-camera projection as country names. They fade in between camera distances of 500 and 450, as the country names
fade out, and **N** toggles both.

- **Source.** `map/positions.txt` gives each province seven placements. The third (text) slot's position, rotation and
  height entry are read into `catalog.province_texts`, indexed by compact province id. Names are the localized
  province names in their own case; Mapfont's lower case is Trajan's small capitals.
- **Curve.** Each name follows one smooth arc fitted to its own province. It is the weighted least-squares quadratic of
  the province's texels in its principal-axis frame, weighted by distance from the province edge. The arc runs between
  the 5th and 95th percentiles along the axis, with its bow held to 12% of the chord. A nearly round province
  (elongation under 1.25) uses its authored text rotation instead.
- **Containment.** A name never leaves its province. It takes the largest size, up to a 5.5-texel line times the
  authored height entry, at which all nine samples of every letter lie inside the province, at three positions along
  the arc. Failing that, a straight line through the province's deepest point is tried. A province with no fit gets no
  name, rather than spilling over its border. Water counts as outside.
- **Cost.** The layout scans the province raster once, when names are first needed. Each camera change only projects
  the stored glyphs that are near the viewport.

The parity captures now draw names at every zoom, since both layers fade with camera distance. Before, captions were
off from zoom 8.

Open: no close-range EU4 reference has been captured. The 5.5-texel cap, the 1.5-texel floor and EU4's own province
name curves are unverified.

### Province names by owner

EU4 names a province after its owner. `common/province_names` holds 100 files of `id = "name"` entries, named
after a tag (`TUR.txt`), a culture (`swedish.txt`) or a culture group (`latin.txt`). A province takes its name from
the first file that names it, in this order:

1. its owner's tag file;
2. its owner's primary culture file;
3. its owner's culture group file;
4. its localized `PROV<id>` name.

All files are loaded at import into `catalog.province_name_sets`, keyed by original province id. Each country carries
its three set indices, and `catalog.province_name(id)` resolves a name by the current owner. 84 entries name a
localisation key instead of a name (for example `PROVINCE132CATALAN`, "Estíria"); these are resolved through the
English localisation.

The map's province names use it, and so do the province window title, capital mentions and tooltips. When a province
changes hands its map name is rebuilt and relaid, so it takes the new owner's name.

In 1444, Lithuanian Kovno is Kaunas and Polish Krakow is Kraków. In northern Italy, Turin is Torino, Milan Milano and
Genoa Genova. The installed test checks Kaunas, Kraków and the unchanged Paris. Some names look like errors but are
EU4's own data: Austrian Steiermark is "Steiamoak" and Lienz is "Lianz".

### Footing on land and smoother fades

Counting only letter centres let Norway's name float over the sea, held by its coastal islands. Now every sample of
every letter counts: at least 70% must stand on the country's land or its lakes, and each letter needs at least three of
its nine samples there. Open sea is still crossed (Sweden over the Gulf of Bothnia), and lakes count as land.

The fades now overlap as a cross-fade:

- country names fade out between camera distances of 550 and 300;
- province names fade in between 520 and 380.

The interactive view eases both opacities toward these targets with a 0.2 s time constant, so a zoom step no longer
snaps them. Captures, which do not advance visuals, draw the targets directly.

The campaign's country summary panel (`realm_window`: name, capital, province and development counts, and a "Province
information" button) is removed from `assets/eu4-preview/campaign.gui`. The inspector switch remains in the province
window, and the external-layout test now probes it there.

### Names over the whole country, and smooth zoom

EU4 lays a name over a country as a whole: Aragon runs from its mainland across the Balearic Sea to Sardinia, while
Norway sits on the southern bulk of its land. Each country now first offers one arc over a single region, built like
this:

- **Region.** The region is the country's largest piece of land plus every piece that borders a sea zone it borders,
  directly or through another piece. Aragon's mainland, Balearics and Sardinia join; Norway's Iceland, which shares no
  sea with the mainland, does not.
- **Arc.** The arc is the weighted least-squares quadratic over the region's cells, as for single pieces.
- **Size.** The line height is capped at 0.45 of the region's width across the arc (5th to 95th percentile).
- **Centre.** The name is centred halfway between the arc's middle and where the land's weight lies.
- **Water.** On this arc a name crosses water freely; only other countries' land counts against it.

If the whole-country arc fits nothing, the per-piece candidates follow as before.

| Name | EU4 heading | Mercator heading | EU4 length | Mercator length |
| --- | ---: | ---: | ---: | ---: |
| Novgorod | −1 | 1 | 284 | 285 |
| Ottomans | 13 | 14 | 249 | 289 |
| Norway | −39 | −54 | 208 | 148 |
| Sweden | −55 | −46 | 302 | 373 |
| Kazan | −13 | −9 | 205 | 184 |
| Perm | 18 | 22 | 164 | 148 |

The mouse wheel now eases the camera toward its target zoom over about 0.12 s, in log scale, keeping the map point
under the cursor pinned; each further notch moves the target. Other zooms (fit, minimap, keys) stay immediate and
cancel the easing.
