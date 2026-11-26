# Installed EU4 interface inventory

The read-only audit examined 8,796 files in the vanilla installation and the central directories of all 122 DLC ZIPs. The ZIPs contain 651 entries under the audited UI-related paths. No archives failed to open. This is an inventory of files available locally. It cannot determine DLC activation or runtime resource precedence.

| Location | Vanilla files | Contents |
| --- | ---: | --- |
| interface | 265 | 129 GUI files, 132 GFX files, and supporting declarations |
| gfx/interface | 7,413 | DDS and TGA images, sprites, masks, backgrounds, icons, and frames |
| gfx/fonts | 54 | BMFont metrics, atlas pages, and supporting data |
| gfx/FX | 45 | Shaders and shader includes |
| localisation | 578 | YAML-format localization, including language variants |
| sound | 441 | UI and game sound resources and support files |

Run the inventory locally with Python and select an output path outside the game installation.

    python tools/inventory_eu4_interface.py "D:\SteamLibrary\steamapps\common\Europa Universalis IV" ui-inventory.json

The JSON records paths, sizes, image headers, named GUI/GFX declarations with source lines, texture and sprite references, font use, sound and localization keys, and matching DLC member paths. The scanner records declaration metadata for review. Runtime reads use the pinned SDK's ordered Clausewitz parser.

The vanilla files include 6,595 sprite definitions, 2,370 icons, 1,993 GUI buttons, 880 windows, 179 checkboxes, 91 progress bars, 47 bitmap font declarations, 36 cornered-tile sprites and 17 animated sprite definitions. Counts preserve original declaration spelling and repeated definitions. Other observed types include masked shields, text sprites, scrollbars, edit boxes, lists, grid containers, pie charts, line charts, and overlapping elements.

## Country-selection resources

- The ordered structure of frontend.gui contains repeated identifiers such as play_button. The first preview resolves the one under lobby. Its GFX_big_button_232 reference resolves to a textSpriteType in general_stuff.gfx and uses a 232×52 uncompressed BGRA DDS.
- The datewidget's selectdate_bg icon resolves through frontend.gfx to the 280×152 lobby_date_bg DDS. Its startdatelabel uses vic_18, which resolves to a single-page 256×256 TGA atlas and BMFont metrics. Country flags come from SDK-resolved installed paths such as gfx/flags/FRA.tga. Frontend and province widgets share visual resources through separately declared GFX names.
- GUI properties such as quadTextureSprite, spriteType, buttonFont, buttonText, Orientation, and clicksound connect separate resources. Several types need runtime data or behavior that cannot be recovered from layout alone.
- The installed button materials reference engine-provided transforms, tint and state parameters, UV offsets, time and animation time. Mercator samples supported textures and supplies its own layout and control behavior. The shader inventory documents resource declarations without distributing shader source. See [shader audit](EU4_SHADER_AUDIT.md).
- The runtime preview covers vanilla EU4. SDK path resolution is available for future UI overrides. DLC mounting and modded UI resolution have not been validated in this milestone.
