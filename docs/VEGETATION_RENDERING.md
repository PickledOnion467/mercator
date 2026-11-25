# Vegetation rendering

Mercator reads `tree_definition` from the resolved `map/default.map`. The installed 1444 map points to `map/trees.bmp`, an indexed 704×293 bitmap. Palette bytes select `mapobject_N` resources in `interface/assets/mapitems.gfx`. The position comes from the center of each nonzero cell, with top-down and bottom-up BMP storage decoded into the province bitmap's north-first coordinates. Unresolved models, ocean cells, and lakes omit the placement. The stock raster has 29,834 nonzero cells before these filters. Forest, pine, mixed, tropical, palm, and savanna assets come from the installed PDX mesh set. The terrain classification list in `map/terrain.txt` describes automatic terrain assignment and plays no role in placing trees.

## Drawing and materials

Each bitmap placement is a modeled tree or cluster and retains its species, original province ID, and stable rotation. The static foliage array is partitioned into 64×32 tiles. A viewport queries only intersecting rows and columns with horizontal wrapping. Terrain mode displays the whole vegetation mask. Political mode uses it where the scenario leaves the terrain unpainted, including applicable wastelands. Press `V` to hide or show tree geometry.

Placement uses the same relief triangle as the map. Tree geometry also follows the triangle's local slope. The renderer uses the authored secondary UV and the instance's rotation to vary height, with a 0.75–1.25 height range reflected in the shader. Meshes are batched by source model and authored level of detail. A screen-space size estimate selects from up to five levels. Missing levels choose the nearest available coarser level, or the finest available level below the requested number. An installed palm mesh omits secondary UVs at its coarsest level. Its material inherits the matching finest level's tint row.

The previous tree shader sampled the installed tint atlas but omitted the geographic overlay and seasonal palette. Pines and broadleaves use different authored rows, and the trees use shared lighting, their own tangent orientation, and an alpha cutout. The new path applies the existing tree tint and a quarter-strength overlay from the resolved seasonal geographic colormap. The tint and season tables are sampled without mip averaging. Tree diffuse and normal textures use a sharper mip bias, as indicated by the native tree effect.

## Seasonal foliage

`Tree_season.bmp` is an 8×16 RGB table. The northern broadleaf row contains colored values while most rows are neutral. Mercator binds the eight named tree transitions in `map/seasons.txt` to the columns in the authored seasonal sequence. Between a transition's start and end, it blends from the preceding column into that transition's column. The result holds through gaps and wraps through New Year. The native shader reveals the table lookup and northern latitude fade. The exact state machine that supplies its column is inferred from the data. The preview uses the existing date and a recurring 365-day timeline with a stable February 29 fallback.

The live 1444 lobby showed dense dark green conifers across unpainted Siberia. It also showed continuous forest coverage in the unowned parts of Canada and the Amazon at distant political zoom. Comparison was qualitative because the camera and zoom settings differed. The omission of geographic and seasonal modulation explained part of the muted color. The remaining differences include native shadows, the exact LOD thresholds, and fine placements on coastlines and steep slopes. The preview derives branch snow from the winter severity raster and surface normals. Graphical culture selection and dynamic weather remain open. [Seasonal rendering](SEASONAL_RENDERING.md).

## Verification

The synthetic renderer checks wrapped tile queries, full-width deduplication, and projected level selection. The installed test samples Sweden's foliage with the geographic and seasonal inputs independently toggled, validates New Year interpolation, and compares geometry submissions across Scandinavia, Central Europe, Russia, Siberia, Canada, the Amazon, Southeast Asia, Japan, and tropical Africa.

Set `MERCATOR_VEGETATION_CAPTURE=1` for regional terrain captures and an isolated adaptive-versus-finest mesh comparison. The capture also writes a political Siberia pair with the tree pass on and off, and matched July and October terrain views of Scandinavia. The dates alter the graphical inputs while the same scenario remains loaded. [Capture instructions](VISUAL_REGRESSION_TESTS.md), [rendering benchmarks](RENDERING_BENCHMARKS.md).
