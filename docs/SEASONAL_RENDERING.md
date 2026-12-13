# Seasonal map rendering

Mercator resolves four authored land colormaps through the pinned SDK's installed-data overlay. The stock winter, spring, summer and autumn images are 2816×1024 BC1 DDS. The camera and the map modes continue to use the 5632×2048 province raster.

The recurring timeline uses the dates in `map/seasons.txt`. Each authored window holds its colormap. Gaps interpolate into the following colormap with a smoothstep. Dates use a 365-day visual year with February 29 sharing February 28. The foliage table follows its own eight authored transition windows and samples the same two geographic colormaps. If a seasonal DDS is absent, that season uses the summer texture. Absent or malformed calendars use summer throughout.

The land's geographic light and animated water surface also use the authored RGB color balances for north, center and south. The profiles interpolate on the same calendar. Mercator converts the stock south-origin equator position of 671 map pixels to north-first texture space and interpolates smoothly between it and either map edge. The source profiles and equator are verified. The choice of interpolation and how it combines with Mercator's diffuse lighting are independent approximations. The sun direction stays fixed.

## Snow coverage

The loader reads `mild_winter`, `normal_winter` and `severe_winter` independently of the SDK's single-value climate index, preserving their overlap with other climate groups. If several winter classes list the same province, the stronger entry wins. Water receives zero winter strength. The stock severity bytes from `common/defines.lua` are 90, 145 and 255. EU4 keeps snow in its fog-of-war texture, one texel per 8×8 map pixels (`FUN_1412ef5d0`, which reads the three NGraphics winter values). Each texel's snow is the larger of the province winter value and a permanent base. The terrain-ID builder `FUN_1412eebf0` sets that base to twice the number of the cell's `terrain.bmp` pixels with index 16, at most 128. Mercator's field matches this. It averages each 8×8 block into a mipmapped two-channel texture with east–west wrapping: red holds the winter strength, scaled by the season's snow ramp, and green holds the permanent base. The shader takes the larger of the two, so the Alpine and Himalayan wastelands stay snowy in summer, as in EU4's 11 November 1444 captures. The stock field is 704×256, or 352 KiB at the base level. A missing elevation, geographic normal or snow noise texture disables this layer.

The renderer ramps snow in and out over the first and last quarters of the winter window. Terrain frost blends the regional field with two frequencies of the resolved `map/terrain/Fogofwar.dds` noise and checks altitude and upward-facing normals. Trees receive snow on higher-facing canopy fragments. Relief and province picking continue to use the existing geometric inputs. The climate texture changes appearance without adding gameplay state.

## Native observations and limits

The installed November 1444 lobby showed dark green Siberian canopy. The January 1492 bookmark showed a cooler palette across northern Canada, Greenland, Scandinavia, northern European Russia and Siberia, with patchy pale uplands. The Amazon and Congo stayed green and the Sahara stayed warm. Bookmark, ownership and camera differ, so these comparisons establish a qualitative reference.

The source files expose color profiles, noise and snow thresholds. Exact native height scale, latitude weighting, HSV handling, the weather field supplied by the executable, snow detail and ice are open. Mercator's winter envelope is deterministic and has no weather simulation. Summer runs skip winter samples. Regional light currently affects the land and animated water passes. River ribbons and static mesh lighting retain their base profiles.

## Reproduce

Set `MERCATOR_SEASON_CAPTURE=1` and run `--eu4-map-parity` against the local installation. The additional fixed-camera captures cover four seasons in Agan, isolated snow and lighting in January, and a snow-free control in Inner Kongo. `seasons.tsv` records the date, palette weights and warmed timings. The local renders and manifests remain outside source control. The snow toggle changed one 8-bit RGB channel by one step in the full 1440p Inner Kongo frame and no channel at 1080p. At the equivalent Agan cameras, the maximum change was 196 and 194 steps respectively. The installed regression's smaller fixed sample in Inner Kongo was byte-identical. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).
