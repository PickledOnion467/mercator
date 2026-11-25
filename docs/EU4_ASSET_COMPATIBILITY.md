# EU4 preview asset compatibility

This audit used the installed EU4 files and the pinned SDK at `cfcdf6b`. It describes the inputs inspected for the Windows world preview.

| Input | Preview support |
| --- | --- |
| `localisation/*_l_english.yml`, `localisation/replace` | Reads numeric province display names. Country names come from the SDK. Historical tag-specific province aliases and language selection remain open. |
| SDK province history and geography | Shows the owner and original ID, three development values, culture, religion, trade good, terrain, area and region. Several of these display their data identifiers. |
| `gfx/flags/*.tga` | Displays the local file referenced by the SDK. Missing or undecodable files leave the flag area empty. |
| SDK city coordinates | Projects national capitals through the flat camera. EU4 positions use a bottom origin. The adapter converts to top-origin raster coordinates and checks that the point lies inside the owned province. If the city point falls outside, it uses the first matching pixel within the capital bounds. |
| `map/terrain/colormap_summer.dds` and `colormap_water.dds` | Optional terrain view uses Alice's existing DDS loader. Both installed textures are 2816×1024 DXT1. The separate tile atlas and normal atlas still need an adapter for EU4 terrain rules. |
| `map/rivers.bmp` | The SDK supplies top-origin 8-bit indices. The installed indexed raster uses 0–2 for markers, 3–11 for river pixels and 254–255 for background. The terrain shader draws a raster river tint. River meshes, flow animation and crossings remain open. |
| `interface/provinceview.gui`, `countryview.gui`, `frontend.gui`, `topbar.gui`, `minimappanel.gui`, `mapmode_more.gui` and related `.gfx` files | Installed files define named controls and sprite references. Sprite definitions reference local textures and may include frame or layout properties. The preview uses a native Windows country selector and province panel. EU4 layout parsing, sprite binding, top-bar behavior and the EU4 map-mode UI remain open. |
| `gfx/models` meshes, animations and asset bindings | Installed files include infantry and ship meshes, shared animations, DDS materials and text asset bindings, including `Units/animation/animation.asset` and `ships/ship_animations.asset`. Alice's XAC/XSM loaders require a separate format adapter to consume EU4 `.mesh` and `.anim` files. Model selection, asset resolution, animation, transforms and material sampling require runtime validation. |

Country labels use a batched glyph atlas and localized names from the SDK. Label placement favors the selected country and then larger countries, increasing density with zoom. It suppresses overlapping text. Labels are anchored near capitals.

The pinned SDK exposes original city, army and port positions and historical leader records. Its scenario interface does not supply formations. The installed history contains no army or navy formation blocks. The installed `common/defines.lua` includes `STARTING_ARMY_SIZE` and `STARTING_ARMY_SIZE_AT_WAR`, described as percentages of force limit. Exact initial formations and deployments still need evidence from runtime or a suitable game save. Movement will require formation data and army-specific rules in addition to the current graph. Cities other than capitals, ports, forts and decorations remain open.

The preview does not enter Alice's Victoria II tick loop. Selecting a country sets Alice's local nation for this preview and focuses the capital. It does not activate AI, economy, networking or military gameplay.
