# Terrain rendering

## Installed data and material sampling

The province bitmap remains the authority for picking. Terrain reads its separate indexed bitmap using the same top-down geographic convention. The sampler wraps adjacent material indices across the horizontal seam and clamps at the north and south raster edges. Map layers, including the terrain definition and both atlases, come from the same resolved vanilla or mod filesystem.

The stock installation used 5632×2048 terrain indices and two 2048×2048 BC3 atlases. The atlases contain four rows and four columns. Map material indices 0 through 15 address atlas tiles, subject to the roles declared in the resolved `map/terrain.txt`. The stock configuration marks 15 as water and 16 as permanent snow. The shader excludes water from the land interpolation and applies the map's static gray permanent-snow tint. Other indices outside the atlas use the geographic colormap. Coastal desert and special coastline remapping still need original-game comparison.

Four adjacent material cells contribute bilinear weights. The diffuse alpha scales each weight by one plus ten times alpha. The same weights blend diffuse color and the full normal vector. Sampling remains within the texel-center bounds of each tile at the chosen authored mip. A camera-footprint estimate selects the mip, and the detail fades towards the geographic colormap at distance. The renderer accepts four-by-four atlases of other sizes and limits the shared mip range to levels with usable tile interiors. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

## Validation

The synthetic GPU test samples the real terrain GLSL in an isolated framebuffer. It checks atlas cell orientation and boundaries, a measured 1:11 alpha-weight ratio, RGB normal axis conversion, map wrapping, authored mips, water, permanent snow and the fallback for indices outside the atlas. The installed test requires the source terrain roles, authored mip 6 and a visible difference when the terrain normal is disabled at the Alpine close-up.

The Anbennar installation resolved a 5632×2048 raster, 6,661 rendered provinces, 1,464 tags and 271 regions. Five capital palette and picking samples passed. A 32×32 close-up on original province 6689 used installed material 13. The capture changed when enabling the diffuse atlas and again when enabling its normal map.

Fixed-camera Mercator before-and-after captures show greater visible relief in Alpine grass and rock and a clearer rendering of the source snow mask in the Atlas Mountains. A vanilla lobby check stayed in political mode. Matched original terrain captures, dynamic snow, seasonal blending and original projection remain open. [Reproduction instructions](VISUAL_REGRESSION_TESTS.md).
