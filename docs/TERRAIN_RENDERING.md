# Terrain rendering

## Installed data and material sampling

The province bitmap remains the authority for picking. Terrain reads its separate indexed bitmap using the same top-down geographic convention. The sampler wraps adjacent material indices across the horizontal seam and clamps at the north and south raster edges. Map layers, including the terrain definition and both atlases, come from the same resolved vanilla or mod filesystem.

The stock installation used 5632×2048 terrain indices and two 2048×2048 BC3 atlases. The atlases contain four rows and four columns. Map material indices 0 through 15 address atlas tiles, subject to the roles declared in the resolved `map/terrain.txt`. The stock configuration marks 15 as water and 16 as permanent snow. The shader excludes water from the land interpolation. EU4 samples tile 15 there instead (open). EU4's terrain-ID texture builder (`FUN_1412eebf0`) rewrites index 16, permanent snow, to 6, the mountain tile. Its atlas lookup (`pdxmap.shader` `calculate_index`, TerrainDiffuse wrapping) shows every other index past the 4×4 atlas as the index modulo 16: 17 shows as hills, and 19 and 35 as desert. Mercator does the same. The same builder also writes a permanent-snow base for EU4's fog-of-war texture, which shows snow on index-16 ground all year ([seasonal rendering](SEASONAL_RENDERING.md)). Coastal desert and special coastline remapping still need original-game comparison.

Four adjacent material cells contribute bilinear weights. The diffuse alpha scales each weight by one plus ten times alpha. The same weights blend diffuse color and the full normal vector. Sampling remains within the texel-center bounds of each tile at the chosen authored mip. A camera-footprint estimate selects the mip, and the detail fades towards the geographic colormap at distance. The renderer accepts four-by-four atlases of other sizes and limits the shared mip range to levels with usable tile interiors. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

## Vanilla atlas level comparison

The installed desktop terrain shader estimates its atlas footprint from the longer of the two screen-space derivative vectors. It selects a discrete mip and keeps the coarsest usable atlas level at distance. The default Mercator shader uses a component-wise footprint and fades from the last usable atlas level to the geographic tint. Set `MERCATOR_TERRAIN_ATLAS_SOURCE_LOD=1` to compare the source-derived footprint and retain the last atlas level on vanilla maps. The option compiles a separate shader variant for both the world draw and the raw material probe. It leaves the resolved atlas layout, authored texture levels and picking raster in place.

A synthetic framebuffer fixture uses a yellow coarsest mip and a red detailed mip. The pixel footprint is large enough for the default shader to fall back to the plain tint. The source-derived shader returns yellow from the clamped mip. The installed run validates material loading and picking with the variant enabled.

At 3440×1440, two registered 1444 lobby cameras in East Asia and the Caribbean produced byte-identical terrain and political captures under both atlas choices. At 1440×603, the same view extents reached the fade range and both choices produced measurably different images. The mean changes below use 8-bit RGB components in the Mercator painted-land mask. The mask remained byte-identical for each comparison. The lower-resolution run establishes the effect of the option. The native reference was captured at 3440×1440.

| Fitted camera at 1440×603 | Painted land pixels | Political mean change | Terrain mean change |
| --- | ---: | ---: | ---: |
| East Asia | 22,710 | 3.490 | 3.748 |
| Caribbean | 181 | 3.978 | 2.936 |

An existing source-inspired post-process reduced the measured native color gap at 3440×1440. [Political color comparison](SCENE_RESTORE.md#fitted-political-map). The atlas mode remains opt-in while wider comparisons are collected.

## Validation

The synthetic GPU test samples the real terrain GLSL in an isolated framebuffer. It checks atlas cell orientation and boundaries, a measured 1:11 alpha-weight ratio, RGB normal axis conversion, map wrapping, authored mips, water, the index 16 to mountain rewrite and the modulo-16 lookup for indices outside the atlas. The installed test requires the source terrain roles, authored mip 6 and a visible difference when the terrain normal is disabled at the Alpine close-up.

The Anbennar installation resolved a 5632×2048 raster, 6,661 rendered provinces, 1,464 tags and 271 regions. Five capital palette and picking samples passed. A 32×32 close-up on original province 6689 used installed material 13. The capture changed when enabling the diffuse atlas and again when enabling its normal map.

Fixed-camera Mercator before-and-after captures show greater visible relief in Alpine grass and rock and a clearer rendering of the source snow mask in the Atlas Mountains. A vanilla lobby check stayed in political mode. Matched original terrain captures, dynamic snow, seasonal blending and original projection remain open. [Reproduction instructions](VISUAL_REGRESSION_TESTS.md).
