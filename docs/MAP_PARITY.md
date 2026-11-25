# EU4 map rendering parity

This is a comparison of the 11 November 1444 Windows world preview against locally installed EU4 v1.37.5.0 Inca (491d). Mercator uses the pinned SDK (`cfcdf6b`) and the original 5632×2048 map. The reference inspection used the live vanilla political lobby and two existing menu terrain screenshots. The live window was 3440×1440. Camera, graphics settings and UI could not be matched to the 1100×590 Mercator framebuffer. Both shared reference images returned Content Unavailable. The Mercator before and after views use identical camera anchors, zoom and output dimensions.

## Landmark-fitted native references

Mercator now fits its camera to points from actual 3440×1440 native screenshots. The live 1444 lobby comparison aligned the Caribbean and East Asia at 0.81 and 1.66 pixels RMS. It confirmed stronger native shallow-water highlights and finer native political outlines at this scale. The closer main-menu Mediterranean terrain reference has 30.40 pixels RMS and an unknown native scenario date. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

## View matrix

Each row has before and after captures in both modes. The vanilla column describes the evidence available for that specific region. Relative scale, brightness and projection remain qualitative.

| Capture | Vanilla evidence | Political comparison | Terrain comparison |
| --- | --- | --- | --- |
| Europe, maximum | European lobby, closer framing unavailable | Visible relief and narrower line hierarchy. Occupation visuals remain open. | Atlas adds close detail. Lighting and angle still differ. |
| Europe, intermediate | Live 1444 lobby | Relief now reads under country RGB. Both orient labels over owned land. EU4's labels curve and use different territory sizing. | Hill and mountain shading are visible. Camera perspective differs. |
| Europe, continental | European lobby and a menu terrain still at different zooms | Mercator keeps country colors and subdued provincial lines. Labels occupy smaller, collision-checked footprints. | Continental landform is legible. EU4 land-to-water luminance remains different. |
| Alps | Visible in European political lobby and menu terrain | Elevated terrain shades ownership and can be picked at its elevated position. | Raised crest and snow materially improve the scene. The bounded shear compresses vertical relief. |
| Northern Italy | Visible in European references | Historical borders still match the source raster. Subpixel coast appearance differs. | Coast and elevation separation improve. Vegetation and placement distance remain unmatched. |
| British Isles | Visible in European references | Coastal halo and thin boundaries are distinct. Label placements differ. | Source surface detail and river lines are visible. Water reflections and seasonal effects differ. |
| Scandinavia | Partially visible in European references | Boundaries and shoreline brighten at coast. Label scope differs. | Bitmap-driven forest patterns and tree tint are implemented when the camera is close enough. Stock forest density and silhouettes remain unmatched. |
| Iberia | Visible in European references | Pyrenean relief now carries through political colors. | Local atlas detail is visible at close zoom. Slope brightness remains different. |
| North Africa | Menu terrain, different camera | Historical ownership and impassable surfaces remain separate. | Desert uses installed atlas and base tint. The original camera and illumination still differ. |
| Middle East | Menu terrain, different camera with an overlay | Rivers and country boundaries use independent geometry. | Local tint, surfaces and relief render. Asset placement has no matched comparison. |
| Central Asia | Unmatched | Central Asian ownership and wasteland patterns visible. | Steppe and highlands visible, with snow represented by the terrain index. |
| India | Unmatched | Owner boundaries remain separate from coast and rivers. | Ganges region tested against the installed river bitmap. |
| China | Live northeast Asia political view, different zoom | Coast and shaded political fills present. EU4 showed denser foliage at the inspected zoom. | Atlas and relief are present. No terrain-only reference. |
| Japan | Live northeast Asia political view, different zoom | Island coastline reads visibly above water. | Coast halo and islands are visible. Original water reflections and distant trees remain different. |
| North America | Unmatched | Unowned land remains distinct from oceans and impassable land. No discovery mask. | Landform and shallow water are visible. No tree density comparison. |
| South America | Unmatched | Country fills and unowned land retained. No discovery mask. | Relief is visible under land; original Amazon vegetation density unverified. |
| Pacific Ocean | Unmatched | Sea-zone lines remain muted. | Water uses the installed color fields, noise normals and reflection cubemap. Fixed paused Pacific framebuffer motion was verified at zoom 6 and 18. |
| International date line | Unmatched | Same camera crosses the horizontal seam and keeps province picking active. | Terrain coordinates and borders wrap. Seam exposure is recorded in both captures. |

A later vanilla lobby observation confirmed the main political material differences in Europe, the Sahara and western India. Mercator now shows terrain-colored unowned and impassable land, reduced fill saturation, and diagonal occupation at Marwar. The camera and display composition still differ from the native lobby. [Political material and verification](POLITICAL_MAP_RENDERING.md).

The same native lobby was inspected close to maximum zoom near Pavia, Genoa and Montferrat. Its international edges showed textured bands on both sides and narrow internal lines. Mercator now uses two installed border textures for close international bands and smooths the shared contour of stroke and political fill. Exact native junction treatment, ribbon scale and camera match remain open. [Border verification](BORDER_RENDERING.md).

## Remaining visual differences

Mercator now has a perspective camera informed by native close-view observations in Lombardy. Exact native field of view, zoom curve and camera settings remain uncertain. Water refraction, river textures, native shadows and fog need matched comparisons. Model attachments, graphical cultures, vegetation density and exact native seasonal transitions need coverage. [Camera and projection](CAMERA_AND_PROJECTION.md).

A live 1444 political view showed curved and rotated labels over Scandinavia and the steppe, vertically oriented text in Iberia, and repeated labels on separated land. Mercator now fits scaled glyphs along ownership-derived routes, including narrow mainland Norway and Portugal, and checks each accepted glyph against the province raster. Detached territories compete for one label per country. Exact native spacing, opacity, and repetition remain open. [Country label rendering](COUNTRY_LABEL_RENDERING.md).

A close native observation near Treviso, Friuli and Venezia showed strong contrast between roofs and walls, visible glints on narrow river segments and textured coastal reflections. Mercator now uses an installed light profile for terrain, water, river ribbons, trees and buildings. Native cast shadows, the river surface material and exact presentation color transfer remain open. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

In the native lobby, unpainted Siberia stayed densely forested at both distant and close political zoom, and the distant world view carried broad canopy coverage in Canada and the Amazon. The preview now draws the authored forest mask on unpainted political land and varies original mesh levels by apparent size. A seasonal table and geographic color affect foliage. [Vegetation rendering](VEGETATION_RENDERING.md).

The seasonal preview now blends the four installed colormaps by date, applies regional light profiles and uses the installed winter lists for deterministic snow. The native January 1492 lobby showed a cooler northern band and patchy pale Siberian uplands while the tropics stayed green. The observations use different bookmarks and cameras. Ice, exact color interpolation and dynamic weather remain open. [Seasonal rendering](SEASONAL_RENDERING.md).

The native religion and trade views show category typography and terrain shading. The diagnostics now use the installed category colors and expose the SDK's water memberships, with documented differences in presentation. [Static map modes](MAP_MODE_SUPPORT.md).

The installed fog texture animates across unobserved territory, and a stationary textured field covers unexplored provinces. Observer changes and discovery fades have synthetic and installed-map framebuffer coverage. Matched native gameplay captures and the native terra incognita material remain open. [Visibility rendering](VISIBILITY_RENDERING.md).

In the registered 1444 lobby views, the default terrain atlas fade had no effect at 3440×1440. Keeping the coarsest authored mip altered pixels at 1440×603. At the larger resolution, the independent seasonal scene pass cut political painted-land mean RGB error from 27.93 to 24.87 in East Asia and 26.94 to 22.63 in the Caribbean. It stays optional while the remaining water and land discrepancies are isolated. [Atlas level comparison](TERRAIN_RENDERING.md#vanilla-atlas-level-comparison), [fitted political comparison](SCENE_RESTORE.md#fitted-political-map).

Vanilla political and terrain overview draws now shade sea-zone boundaries. The comparison registered native and Mercator views, isolated offshore transects and measured the border contrast apart from the background water color. The same source province IDs remain available for picking. [Overview sea-zone borders](BORDER_RENDERING.md#vanilla-overview-sea-zone-borders).

The vanilla overview now allows country names based on territorial screen area and installed font metrics. The fitted East Asia view shows Mongolia, Korchin and Solon at a scale where the previous province-count rule omitted them. [Country label comparison](COUNTRY_LABEL_RENDERING.md#verification-and-open-differences).

Vanilla overview typography now uses the installed map-name shader's linear mip blend and minus-one bias. The fitted comparison isolates each setting using the same glyph layout and background. [Glyph atlas sampling](COUNTRY_LABEL_RENDERING.md#glyph-atlas-sampling).

The flat overview now tests longer straight baselines inside the owning territory and preserves the direction of large angled labels. The native comparison measures size and heading for representative East Asian names. [Overview label placement](COUNTRY_LABEL_RENDERING.md#overview-label-placement).

Border strokes stop at the northern and southern raster edges in flat, raised and tilted views. Installed vanilla fixtures preserve the selected outlines on the map and verify the original province IDs on both sides of the Pacific seam. [Raster edges and the date line](BORDER_RENDERING.md#raster-edges-and-the-date-line).

Vanilla political overview borders now leave more of the original fill and shoreline visible. The registered comparisons isolate the country and coast stroke contributions and measure them against EU4's composed boundary bands. [Political overview borders and coasts](BORDER_RENDERING.md#vanilla-political-overview-borders-and-coasts).

Vanilla coastline and country contours now round raster steps using shared subpixel crossings. Fixed-camera comparisons at Tunis, Genoa and Venice show the visual change and verify that the raw province IDs stay fixed. [Contour geometry and verification](BORDER_RENDERING.md#subpixel-coastline-and-country-contours).

## Total conversion check

The installed Steam Workshop Anbennar layer overrides the 1444 province raster, definitions, heightmap, normal map, atlases, country history and regional hierarchy. With the pinned SDK, the standalone snapshot resolved 1,464 country tags, 271 regions, 57 superregions, 10 continents and zero unmapped province pixels on its 5632×2048 raster. The engine rendered 6,661 provinces and opened the mod-provided heightmap and atlas. It verified five capital pixels against their historical colors and original IDs (A01/67, A02/113, A03/115, A04/10, A05/138). The hidden build was ready in 2,970 ms in this run. This covered a stock-sized replacement world with a much larger definition set. Elder Scrolls Universalis rendered with a different 4608×2304 raster, 9,709 provinces and mod-provided terrain and water resources. Custom atlas layouts and native launcher playsets still need separate verification.

Fixed-camera comparisons isolate the new ground decorations in Cairo and Kalahari. The installed Anbennar run also rendered the mod's temple in Eduz-Vacyn and retained its original province ID. The native close Cairo inspection showed more extensive city sprawl, different fort placement and stronger shadows than the current Mercator implementation. [Model compatibility](MODEL_COMPATIBILITY.md), [graphical mod compatibility](GRAPHICAL_MOD_COMPATIBILITY.md).

See [Graphics pipeline](GRAPHICS_PIPELINE.md), [Visual regression tests](VISUAL_REGRESSION_TESTS.md) and [Rendering benchmarks](RENDERING_BENCHMARKS.md).
