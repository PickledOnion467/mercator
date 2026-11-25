# Fog of war and terra incognita

The preview accepts visibility snapshots in the same compact province order as its political palette. Each snapshot associates one nonzero observer identifier with the full palette, including the reserved zero entry. The renderer uses three states.

| State | Map presentation |
| --- | --- |
| Visible | The original composed scene, including terrain, water and map objects. |
| Explored and unobserved | The scene stays readable under moving, partially desaturated shadow. |
| Unexplored | An opaque textured field replaces the scene. Fully concealed provinces reject direct map selection. |

On the render thread, call `set_visibility(observer, provinces, fade)` with a span of `preview_visibility` and an optional duration. The renderer keeps a compact copy of the states. Updates for the current observer interpolate from the current material weights and repeat submissions preserve the in-flight transition. An observer change takes effect on the first draw under the new snapshot. An empty span restores the ordinary preview. The launch path remains fully visible. The renderer advances an active fade using the visual clock, including while the scenario clock is paused.

## Observed data and renderer behavior

The installed shader declarations show a map-aligned visibility field, an animated tiled fog sample and a separate terra incognita sample. The preview uses the installed `map/terrain/Fogofwar.dds` through the existing local asset resolver. The stock file is 512×512 BC3. The graphite field uses independently chosen colors, with stationary grain derived from the same texture. The original terra incognita material source, opacity, edge filtering and transition timing remain unresolved. Native visual parity has yet to be checked in a live session with visibility enabled.

The GPU receives four normalized bytes per province in a 256×256 lookup. On a changed snapshot, uploads cover the occupied rows and optional tail. During a transition only the uniform weight and visual time change. The shader samples the nearest four source-raster cells to smooth the mask locally and wraps horizontal samples. The geography picker retains its categorical raster and existing relief intersection.

An active pass copies one viewport-sized scene color texture, then evaluates the mask across the preview terrain. In perspective, a fresh depth pass resolves the front surface, including on slopes. The saved color keeps edge pixels stable if the depth pass submits a more distant fragment first. When the observer has no obscured provinces and no transition is running, the pass skips the copy and draw. Country-label layouts are refreshed on changed active snapshots and tested against the target exploration state. Anchor-based sites and meshes are skipped over fully concealed provinces. The field follows the rendered surface, so the outside silhouette is still visible. The snapshot is display state and does not control tool menus, player knowledge, game saves, or network disclosure.

## Verification

Set `MERCATOR_VISIBILITY_CAPTURE=1` with `--eu4-map-parity` to capture a synthetic visibility partition over the installed historical map. The offscreen preset includes an unobscured frame, two observer states and six frames through a 400 ms discovery transition. The `visibility.tsv` manifest records the transition time, weight, dimensions, CPU submission time and GPU draw time.

Synthetic framebuffer checks cover the three states, selection behavior, clearing visibility, repeated submissions, interrupted transitions and observer switches. The installed-map GPU regression checks moving fog and stationary terra incognita at Paris, preserved raw picking under relief, unchanged visible pixels during an active pass, and reuse of the country-label layout during the fog animation. The verified status is visually verified in Mercator. The accompanying comparison uses the same installed assets. Native shader inputs were inspected locally, and native gameplay visual comparison remains open. Country visibility calculation, discovery, intelligence and line of sight still require a simulation producer.
