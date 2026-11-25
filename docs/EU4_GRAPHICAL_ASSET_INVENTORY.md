
# Installed EU4 graphical asset inventory

Inventory of the Windows EU4 v1.37.5.0 Inca installation and Steam Workshop Anbennar (1385440355). The scanner reads headers, paths and archive metadata. It leaves the installation and mod directory untouched. It opens ZIP members in place and exports metadata without exporting original image or mesh bytes.

```powershell
python tools/inventory_eu4_graphics.py "D:\path\to\Europa Universalis IV" "C:\path\to\eu4-graphical-assets.tsv" --mod "D:\path\to\Anbennar"
```

The TSV contains the origin, DLC archive path where applicable, relative asset path, file and surface shape, dimensions, compressed and channel formats, declared mip count, alpha metadata, orientation where the format specifies it, and unresolved headers. Its companion JSON is the scanner's standard output. The local scan covered 25,400 resources and 122 DLC ZIPs and reported zero read errors. It found 11,060 loose vanilla resources, 6,423 archive members, and 7,917 loose Anbennar resources. The stock installation has no `gfx/map/` directory. Map-adjacent art also appears in `gfx/mapitems/`, `gfx/entities/` and `interface/assets/`. Twenty-one vanilla model/animation files lack the PDX signature handled by the scanner. They remain format unknown. The inventory records asset availability across all DLC ZIPs independently of active DLC selection.

## Resources with an identified map role

Dimensions refer to the top level. Mip counts include the top level. BC1 may encode one-bit transparency. A channel declaration identifies storage and does not determine whether the content contains transparency.

| Installed path | Observed format | Evidence of role | Engine use and remaining checks |
| --- | --- | --- | --- |
| `map/provinces.bmp`, `map/definition.csv` | 5632×2048 BGR24 bottom-up, uncompressed, no alpha | Paths declared in `map/default.map` | SDK decodes RGB to original IDs. Alice imports compact IDs for map rendering and picking. |
| `map/heightmap.bmp` | 5632×2048 indexed BMP with grayscale palette, bottom-up, uncompressed | `map/default.map`, `pdxmap.shader` elevation lookup, `pdxwater.shader` height input | Full indexed height source, compact relief grid, half-resolution derived bed. The camera shear and stock perspective remain different. |
| `map/world_normal.bmp` | 2816×1024 BGR24 bottom-up | `pdxmap.shader` height normals | Preview uses macro normals. Stock shader reads R/B/G into plane-space axes. Diffuse response remains an approximation. |
| `map/terrain.bmp`, `map/terrain.txt` | 5632×2048 indexed BMP and scripted categories | `map/default.map`, `pdxmap.shader` geographically sampled material choices | SDK exposes the raster. Preview samples four adjacent categories. Atlas layout uses the current four-by-four sheet. |
| `map/terrain/atlas0.dds`, `atlas_normal0.dds` | 2048×2048 BC3 RGBA, 12 mips each | Terrain shader diffuse and normal maps | Alice DDS upload uses compressed levels. Tile mapping and encoded channel usage need more material evidence. |
| `map/terrain/colormap_summer.dds`, `colormap_water.dds` | 2816×1024 BC1, 12 mips | Land/water color fields in native shaders | Preview uses installed maps. Baseline loading overrides minification to bilinear and palette blending differs from stock refraction. |
| `map/terrain/colormap_autumn.dds`, `colormap_spring.dds`, `colormap_winter.dds` | 2816×1024 BC1, 12 mips each | Seasonal companions to the summer field | Seasonal sampling pending. |
| `map/terrain/occupation.dds`, `occupation_terrain.dds` | 128×128 BGRA8 and BC3 RGBA respectively, eight levels each | Map shader declares and repeats an alpha mask for secondary province color. Both installed textures contain diagonal stripe alpha. | Political view uses the resolved `occupation.dds` mask and historical controller RGB. Terrain-mode packed secondary colors remain pending. |
| `map/terrain/waternormal.bmp` | 512×512 BGR24, no alpha | Water sampler declared. Content is uniformly RGB (129,129,255) in this installation | Used by the baseline as a normal contribution. The shipped stock wave function obtains variation from the noise sampler. |
| `map/terrain/noise-2d.dds` | 256×256 RGBA8 with BGRA storage masks, one declared level | `pdxwater.shader` reads animated RGB noise normals from two independently moving samples | The baseline uploads this texture and generates mips. It uses two channels and a narrow positive sparkle contribution. |
| `map/terrain/reflection.dds` | 1024×1024 BC1 cubemap, six faces, 11 mips per face | `ReflectionCubeMap` and reflected-ray sample in `pdxwater.shader` | 2D upload rejected cubes before this phase. The extended DDS path owns a compressed cube texture. Its use in the water pass is tracked separately. |
| `map/terrain/water_border.dds`, `foam.dds`, `underwater_terrain.dds` | 512×512 BC2 RGBA, 256×256 BC3 RGBA, 128×128 BC3 RGBA | Contents and headers observed. Filename alone leaves active binding unresolved. | Unbound pending native references. |
| `map/terrain/ice.dds`, `ice_normal.dds` | 256×256 BC3 RGBA, one and nine levels | Ice diffuse and normal sampling in water shader, controlled by snow coverage | Unbound. Requires geographic seasonal state. |
| `map/rivers.bmp`, `map/terrain/RiverSurface_diffuse.dds`, `RiverSurface_normal.dds`, `Riverbottom_Diffuse.dds`, `River_normal.bmp` | Indexed 5632×2048 river raster. 1024×128 BC3/BC1/BC3/BGR24 masks and material textures | `river.shader` declares surface and bottom inputs | Preview uses raster topology and colored strokes. Native material data remains unbound. |
| `map/terrain/border0.dds` through `border7.dds` and associated corner/data files | Mixed BC2, BC3, RGBA8 or TGA. Dimensions vary by role. | `border.shader` and corresponding border assets | Geography uses independently extracted contours and procedural line coverage. Texture slot meanings and corner geometry still require verification. |
| `map/trees.bmp`, `map/terrain/Tree_tint.bmp`, `Tree_season.bmp` | 704×293 indexed, 16×16 and 8×16 BGR24 | `interface/assets/mapitems.gfx` indexes placeable meshes. `tree.shader` uses secondary UV tint. | Uses source placement and tint with per-instance variation. Native density, season lookup and visibility criteria remain open. |
| `map/positions.txt`, `map/ambient_object.txt`, `map/seasons.txt` | Clausewitz text | Geographic sites, ambient objects and seasonal configuration | Selected city/port/fort slots are loaded. Ambient and seasonal behavior pending. |
| `gfx/models/`, `gfx/entities/`, `interface/assets/buildings.gfx` | PDX mesh and animation streams, text entity declarations, material DDS textures | Mesh blocks carry positions, normals, tangents, UVs, triangle indices and material references | Supported static sections are uploaded as instanced meshes. Alternate encodings, attachment behavior and DLC model selection remain open. |
| `gfx/fonts/Mapfont.fnt`, `Mapfont.dds` | Text glyph geometry and kerning plus 1024×1024 masked BGRA8 DDS, 11 levels | `mapname.shader` samples the alpha-bearing atlas | Installed font drives label quads. Country paths remain straight, with unresolved containment and letter-spacing parity. |
| `gfx/interface/`, `interface/provinceview.gui`, `interface/provinceview.gfx`, `interface/countryview.gfx` | UI layout and sprite declarations; DDS, TGA and PNG assets | UI definitions identify framed sprites | Selected sprite references and flags load from the installation. Existing native Mercator UI draws the controls. |
| `gfx/FX/`, `common/defines.lua` | Native graphical configuration and HLSL-style shader sources | Evidence for texture semantics, lighting direction, water normal calculation, projection and terrain sampling | Reviewed as behavioral evidence. The renderer uses independently implemented GLSL. |

See [pipeline audit](GRAPHICS_PIPELINE_AUDIT.md) for ownership of the implementation and its verification state.
