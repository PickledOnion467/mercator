# Static map modes

Open the mode menu with `F2` or by right-clicking the map-mode button. `M` switches between political and lit terrain views. The 19 diagnostic modes use the 11 November 1444 snapshot. They display unlit colors and use the same province picking as the ordinary map. Country labels remain available in the country view. Other diagnostics avoid displaying country labels across unrelated categories.

| Mode | Displayed data and colors |
| --- | --- |
| Political | Historical owner colors, terrain light and the installed occupation overlay |
| Terrain | Installed elevation, geographic normals, seasonal textures, water and rivers |
| Province IDs | Stable colors from original province identifiers, including sea and lake zones |
| Countries | Historical owner RGB and original unowned, impassable and water colors |
| Culture | Historical culture keys and deterministic category colors |
| Religion | Province religion and the RGB triplets in `common/religions` |
| Development | Sum of base tax, base production and base manpower, using a fixed ramp from 0 to 40 |
| Administrative, Diplomatic, Military development | Base tax, base production and base manpower on the same component ramp from 0 to 20 |
| Trade goods | Historical good and the normalized RGB triplets in `common/tradegoods` |
| Areas, Regions, Superregions, Continents | SDK membership and authored colors where supplied by the corresponding map files |
| Trade nodes | SDK node membership and the installed RGB colors, including assigned sea zones |
| Terrain categories | SDK province terrain and the authored category colors in `map/terrain.txt` |
| Climate | Tropical, arid, Arctic and the temperate display class for land outside those lists |
| Winter severity, Monsoon severity | Separate none, mild, normal and severe membership tracks |
| Impassable terrain | The SDK's impassable land flag, independently of climate |

Authored byte and fractional RGB fields use their respective numeric ranges. Definitions are resolved in SDK layer order. A valid later color replaces the earlier color for that key. Missing and invalid fields fall back to the stable category palette when a valid value is unavailable. Generated colors also cover cultures and regional categories without a declared color. Development ramps saturate at their upper endpoints.

The climate file contains overlapping climate, winter, monsoon and impassable lists. Mercator reads the three climate families from the resolved file and keeps them independent of the SDK's impassable flag. Severe wins over normal and mild within each severity family. Primary climate ties use Arctic, then arid, then tropical. Water retains its standard palette in climate and development views. Area, region, superregion, continent and trade modes can display water membership when it exists in the source. A water style override applies to the ordinary map only.

## Validation and presentation limits

The synthetic suite covers numeric color ranges, malformed entries, layer precedence and independent overlapping climate groups. The installed data suite checks province captures against known original IDs and color values. Paris checks the definition colors and development values of 8 tax, 8 production and 7 manpower. The Coast of Holland verifies hierarchy and English Channel trade membership under a custom water tint. Agan, Inner Kongo, Toungoo and Kalahari verify overlapping climate and impassable classifications.

Native EU4's religion and trade views were inspected at the same 1444 bookmark. They show terrain shading, geographic category labels and ordinary water styling. The diagnostic views expose the category data as solid colors and show assigned water zones where applicable. Native category typography, religious secondary overlays and trade route widgets remain open. Trade value, trade power, devastation and other gameplay-derived overlays require simulation inputs.

The installed Anbennar layer rendered all 21 views. An independent capture sampler located province 67 through the installed definition and province bitmap and confirmed the authored Regent Court RGB (182, 182, 182) and the three development inputs (9, 8, 7). A separate color-only fixture changed Paris's religion RGB from (204, 204, 0) to (57, 13, 241) while preserving the complete political capture byte for byte.

Set `MERCATOR_STATIC_CAPTURE=1` with `--eu4-map-parity` or with a `--eu4-map-mod` capture. The output contains all 21 views at one overhead camera and a `static-modes.tsv` timing manifest. Set `MERCATOR_PARITY_SIZE` to select the framebuffer size. [Visual regression tests](VISUAL_REGRESSION_TESTS.md), [graphical mod compatibility](GRAPHICAL_MOD_COMPATIBILITY.md).
