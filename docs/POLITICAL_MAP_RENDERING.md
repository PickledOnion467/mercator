# Political map rendering

## Installed resources and ownership

The SDK snapshot supplies the 11 November 1444 owner and controller for each original province. Mercator stores the presentation palettes by its existing compact province ID and keeps the original country colors in the scenario and country diagnostic view. Only owned, passable land receives the political tint. Uncolonized land and impassable land retain the full terrain material. Oceans and lakes continue through the water pass.

The domestic color contribution uses the diffuse atlas blended with the geographic summer colormap. The atlas contribution first receives a half-strength geographic overlay, then supplies luminance weighted at 0.40. Historical RGB contributes 0.45 before illumination. This interpretation follows the observed color-mode behavior of the installed `gfx/FX/pdxmap.shader` and the direction and diffuse response in the map lighting definitions. The political material uses the geographic normal, and the terrain material additionally uses the detail normal. This keeps historical ownership recognizable with less saturation than a direct RGB fill. The previous renderer used a slope multiplier on the raw palette, leaving out the underlying texture luminance.

The contour shader blends the two shaded sides of a boundary using the existing geometric coverage. Switching between political and terrain still interpolates the final colors. Screen-to-map conversion reads the original categorical raster.

## Historical occupations

When the parsed controller differs from the owner on painted land, the mod-resolved `map/terrain/occupation.dds` supplies the stripe alpha. The texture is 128×128 masked BGRA8 in this installation with eight mip levels. Its alpha ranges from zero to one and repeats diagonally. The texture tiles in geographic coordinates with a nominal eight-map-texel repeat. Mercator uses an integer repeat count horizontally to maintain continuity on modded map widths.

The secondary color comes from the controller's country definition. The three occupied province IDs in the installed snapshot are 514 Marwar (MER), 2771 (ETH) and 4282 (RAS). All three resolve to REB with RGB (30, 30, 30). The controller is displayed in the province panel. The optional mask is loaded only when the snapshot has a recognized occupation. Missing masks omit the stripes. Unresolved controllers are reported in the installed-test output.

## Verification and open differences

The synthetic GPU fixture checks the political lighting and luminance formula with known atlas inputs, including weighted transitions. The installed test verifies that changing the diffuse atlas affects political rendering, while disabling the detail normal leaves a painted Alpine sample unchanged. Central Sahara (1794) and the Falklands (1095) produce the same interior color in political and terrain views while retaining their original IDs. The Marwar fixture checks that enabling the installed alpha mask produces both unstriped owner pixels and exact controller-colored pixels and captures the close-up.

The live vanilla 3440×1440 lobby showed terrain-colored Sahara, thin internal lines, muted ownership in central Europe and a black diagonal occupation at Marwar. This is a qualitative comparison with Mercator's fixed-camera captures. Zoom, camera angle, lighting settings and UI have not been matched. Distance fog, seasonal terrain, optional colored wastelands and the terrain-mode occupation encoding remain open. [Border rendering and selection](BORDER_RENDERING.md).
