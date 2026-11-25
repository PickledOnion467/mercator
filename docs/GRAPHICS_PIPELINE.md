# EU4 graphics pipeline

## Installed resource audit

All reads use a local installation. The stock install has no `gfx/map/` directory. The relevant path families are `map/`, `gfx/FX/`, `gfx/models/`, `gfx/entities/`, `gfx/interface/`, `gfx/fonts/` and `interface/assets/`. No stock binaries, shader source, textures or meshes are stored in Mercator source control.

| Source | Observed format and role | Mercator use |
| --- | --- | --- |
| `map/default.map`, `provinces.bmp` | map metadata and 5632×2048 RGB24 province raster | Pinned SDK imports and maps original IDs to compact Alice indices. The original bitmap remains authoritative for picking. |
| `map/heightmap.bmp` | 5632×2048, indexed 8-bit BMP with grayscale palette, observed samples 0–241 | Parses the map-declared filename, validates dimensions and grayscale palette and resamples the existing 200×200 land mesh. |
| `map/world_normal.bmp` | 2816×1024 RGB24, two slope channels with blue close to up | Macro terrain and political light. |
| `map/terrain.bmp`, `map/terrain.txt` | 5632×2048 indexed raster and terrain configuration | Resolves water and permanent-snow roles from the installed configuration, then blends the neighboring land materials. [Terrain details](TERRAIN_RENDERING.md). |
| `map/terrain/atlas0.dds`, `atlas_normal0.dds` | 2048×2048 BC3 in the baseline, four-by-four sheets with authored mipmaps | Uses per-mip tile bounds, diffuse-alpha weighting and tangent-space normals. Atlas dimensions come from the DDS. [Lighting details](LIGHTING_AND_MATERIALS.md). |
| `map/terrain/colormap_*.dds` | diffuse color fields for land seasons and water, 2816×1024 BC1 in the stock installation | Authored seasonal terrain tint, seabed color and a separate water color field. [Seasonal rendering](SEASONAL_RENDERING.md). |
| `map/rivers.bmp` | 5632×2048 indexed BMP, river networks and channel/source/mouth codes | Traces cardinal and unambiguous diagonal links, smooths ordinary bends through cell-edge midpoints and distinguishes two stroke widths. The opt-in vanilla material adds installed diffuse and normal maps. [River material](RIVER_MATERIAL.md). |
| `map/terrain/waternormal.bmp`, `noise-2d.dds` | 512×512 RGB24 normal map, effectively flat in the stock installation, and 256×256 RGBA noise with varying channels | Two scrolling noise samples perturb water lighting. Sub-sea height and nearby land derive a shallow-water band. Sea and lake pixels remain distinct. |
| `map/terrain/reflection.dds` | 1024×1024 BC1 cubemap, six faces and 11 mip levels | Uploaded in compressed form and sampled by the water reflection pass. |
| `map/terrain/underwater_terrain.dds` | 128×128 BC3 seabed tile with eight mip levels | Opt-in cached refraction target. The ordinary preview retains its color-field water composition. [Experimental water refraction](WATER_REFRACTION.md). |
| `map/trees.bmp`, `Tree_tint.bmp`, `Tree_season.bmp` | 704×293 indexed placement raster, 16×16 RGB tint and 8×16 RGB seasonal input | Authored clusters, terrain-aligned instance placement, mesh levels, geographic and seasonal color. [Vegetation rendering](VEGETATION_RENDERING.md). |
| `map/positions.txt`, `ambient_object.txt` | city, unit, port and decoration positions | Positions feed cities, forts and ports. Visible stationary land decorations use the ambient placement file. [Map object compatibility](MODEL_COMPATIBILITY.md). |
| `map/seasons.txt`, `map/climate.txt`, `map/terrain/Fogofwar.dds` | date windows, regional light, province winter severity and tiled noise | Seasonal terrain and canopy snow. The shared fog texture is also used by observer visibility. [Seasonal rendering](SEASONAL_RENDERING.md), [visibility rendering](VISIBILITY_RENDERING.md).
| `gfx/models/`, `gfx/entities/`, `interface/assets/{buildings,mapitems}.gfx` | binary PDX geometry, materials and scripted entity/asset references | Static meshes sample installed diffuse, optional normal and specular textures. Tangent frames and secondary UVs are consumed when present. Existing rig previews remain available. |
| `gfx/fonts/Mapfont.fnt`, `Mapfont.dds` | one-page text bitmap font with glyphs and kerning, 1024×1024 RGBA mipmapped atlas | Country labels are converted to the stock ANSI glyph set and cached, then rendered in one instance batch. Missing characters use the question glyph. A Win32 font is available if the stock font fails to load. |
| `gfx/FX/{pdxmap,pdxwater,river,border,pdxmesh,tree,mapname}.shader` and `constants.fxh` | rendering setup, texture semantics, displacement and lighting evidence | Format and inputs were inspected. The renderer uses independently written GLSL. |
| `common/defines.lua` | camera heights, look-at settings and map-lighting parameters | Native minimum/maximum heights are 50/3000 in game units. Mercator keeps its normalized camera scale and independent detail thresholds. |

The optional GPU probes expose raw raster values, height, sampled normals, shallow-water weight, and the textures actually bound during the map draw. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

## Render stages

1. Import geographic and 1444 data through the pinned SDK. Build the compact province texture, color palettes and existing province boundary mesh. Diagnostic palettes use the same compact index as picking. Trade mode resolves node membership through SDK data.
2. Sample the installed heightmap on the preview grid. The perspective camera projects terrain, river endpoints, and map objects through one clip transform. Mouse rays traverse the same triangles and return the frontmost visible province ID. [Camera and projection](CAMERA_AND_PROJECTION.md).
3. Draw land and water from the raster. The political material uses terrain luminance and geographic normal lighting beneath the ownership palette. Unpainted land retains the full terrain material, and historical occupation uses the installed stripe mask. The diagnostic palettes remain unlit. [Political map rendering](POLITICAL_MAP_RENDERING.md).
4. Draw classified antialiased boundaries. Close contours share coverage with the fill and add installed political border materials. Distant lines and rivers retain tiled indirect drawing. The categorical raster remains authoritative for picking and geography. [Borders and coastlines](BORDER_RENDERING.md).
5. Draw visible static meshes and vegetation with the existing OpenGL instance buffers. Share the resolved sun with terrain, water and river ribbons, with separate ambient and diffuse profiles for map and objects. Packed specular alpha and the camera determine static mesh highlights. [Lighting and materials](LIGHTING_AND_MATERIALS.md). Trees use the resolved placement bitmap and authored mesh levels. Unpainted political land retains the canopy. [Vegetation rendering](VEGETATION_RENDERING.md).
6. Project candidate paths through contiguous owned land. Size and rotate country-label glyphs along the projected paths and check their bounds using the same province picking as the mouse. Reuse the instance buffer on a fixed camera. [Country label rendering](COUNTRY_LABEL_RENDERING.md).
7. If the active observer has unobserved or unexplored territory, resolve the frontmost map surface and composite visibility over the scene color. The fully visible preview skips the extra texture copy and draw. [Visibility rendering](VISIBILITY_RENDERING.md).

`M` toggles political and terrain. `F2` or right-clicking the map-mode button opens the 21-mode menu. `N` toggles names and `V` toggles vegetation. `MERCATOR_WATER_COLOR` accepts a `#RRGGBB` value and `MERCATOR_WATER_SHADE` accepts a number between zero and one.

Diagnostic modes use the static scenario, original definition palettes, and generated colors for categories without authored values. Three development components and separate climate and severity modes expose individual inputs. The geographical and trade modes can show assigned water zones. [Static map modes](MAP_MODE_SUPPORT.md).

The Windows mod entry point accepts explicit directory layers in priority order. It shares the pinned SDK's resolver for snapshot data, heightmap declarations, atlases, colormaps, normals, fonts and flags. An overriding directory can prevent fallback under SDK `replace_path` rules. Mesh definitions and texture references both resolve through the overlay. Texture lookup uses the mesh’s logical game directory. [Map object compatibility](MODEL_COMPATIBILITY.md). A mod session has its own in-memory state and does not reuse the vanilla preview save.
