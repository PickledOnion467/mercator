# EU4 preview asset compatibility

This audit used the installed EU4 files and the pinned SDK at `cfcdf6b`. It describes the inputs inspected for the Windows world preview.

| Input | Preview support |
| --- | --- |
| `localisation/*_l_english.yml`, `localisation/replace` | Reads numeric province display names. Country names come from the SDK. Historical tag-specific province aliases and language selection remain open. |
| SDK province history and geography | Shows the owner and original ID, three development values, culture, religion, trade good, terrain, area and region. Several of these display their data identifiers. |
| `gfx/flags/*.tga` | Displays the local file referenced by the SDK. Missing or undecodable files leave the flag area empty. |
| SDK city coordinates | Projects national capitals through the flat camera. EU4 positions use a bottom origin. The adapter converts to top-origin raster coordinates and checks that the point lies inside the owned province. If the city point falls outside, it uses the first matching pixel within the capital bounds. |
| SDK city and port positions, and `history/provinces` | The `Sites` overlay draws city positions on their own provinces and qualifying port positions on the province or its neighboring sea zone. Fort markers reflect dated `fort_15th` through `fort_18th` history on 11 November 1444, at verified city positions. These are 2D map markers. They confer no movement restrictions or other gameplay behavior. |
| `map/terrain/colormap_summer.dds` and `colormap_water.dds` | Optional terrain view uses Alice's existing DDS loader. Both installed textures are 2816×1024 DXT1. The separate tile atlas and normal atlas still need an adapter for EU4 terrain rules. |
| `map/rivers.bmp` | The SDK supplies top-origin 8-bit indices. The installed indexed raster uses 0–2 for markers, 3–11 for river pixels and 254–255 for background. The terrain shader draws a raster river tint. River meshes, flow animation and crossings remain open. |
| `interface/provinceview.gui`, `countryview.gui`, `frontend.gui`, `topbar.gui`, `minimappanel.gui`, `mapmode_more.gui` and related `.gfx` files | The native province panel binds the installed development icon. The historical country panel binds the first frame of the government tab atlas. Sprite lookup supports `iconType` and `guiButtonType`; when a named TGA is absent it checks the corresponding DDS path. These bindings use the installed templates without importing their full layouts. The top bar, masked flag effects and military panel remain open. |
| `gfx/models` static building meshes and asset bindings | The close-up Sites layer resolves a country's graphical culture through `buildings.asset` and `buildings.gfx`, reads local `@@b@` meshes, and draws positions, normals, indexed triangles and diffuse DDS materials. It applies the installed mesh scale and the recorded city or port rotation. It uses a flat-map tilt and basic directional lighting. Stock city and port models at Stockholm and a dated fort at Genoa passed geometry and framebuffer checks. |

Country labels use a batched glyph atlas and localized names from the SDK. Label placement favors the selected country and then larger countries, increasing density with zoom. It suppresses overlapping text. Labels are anchored near capitals.

The pinned SDK exposes original city, army and port positions and historical leader records. Its scenario interface does not supply formations. The installed history contains no army or navy formation blocks. The installed `common/defines.lua` includes `STARTING_ARMY_SIZE` and `STARTING_ARMY_SIZE_AT_WAR`, described as percentages of force limit. Exact initial deployments and movement still need formation data.

The installed military asset check reads the western infantry, cavalry horse, artillery and early carrack geometry, diffuse references, inverse bind matrices and sampled animation tracks. It composes parent-space transforms for the infantry hand node, artillery muzzle and ship gun locator. Singular bind matrices are accepted for nodes with a sampled transform. A node without an invertible bind or a sampled transform is excluded from attachment validation. The checked animation samples remain CPU diagnostics. Skinning and attachment drawing through the existing Alice animator are open.

The close-up terrain view maps installed `trees.bmp` indices to `mapobject_*` entries in `interface/assets/mapitems.gfx` and draws local tree and foliage meshes. The current renderer uses alpha cutouts, authored mesh levels, seasonal foliage color and canopy snow. Wind, exact placement parity and effects from `map/ambient_object.txt` remain open. [Vegetation rendering](VEGETATION_RENDERING.md), [seasonal rendering](SEASONAL_RENDERING.md).

The preview does not enter Alice's Victoria II tick loop. Selecting a country sets Alice's local nation for this preview and focuses the capital. It does not activate AI, economy, networking or military gameplay.
