# External Mercator interface layouts

The campaign HUD and inspector are loaded from a GUI definition at startup. The application chooses the file in this order.

1. The absolute or working-directory-relative path in MERCATOR_UI_LAYOUT.
2. The mounted data file at interface/mercator_campaign.gui.
3. The engine's assets/eu4-preview/campaign.gui.

Every path supplies the same named mercator_campaign root. A window can be moved, scaled, nested, clipped, and given a different child order or artwork by editing the file and restarting. No C++ or executable changes are required. The integration test runs the same Release executable twice. Its second run uses the independently authored fixture at tests/fixtures/eu4_ui/overlay/interface/mercator_campaign.gui.

## Authoring a window

Use ordered blocks under guiTypes. Declare a windowType or containerWindowType with a name, position and size. Child positions are relative to that container and use the Alice anchor convention. For example, an UPPER_RIGHT child at x = -180 starts 180 layout units left of its parent's right edge. Coordinates and dimensions are scaled from layout units at the current DPI. A listBoxType or an explicit clipping flag bounds its children.

| Source field | Runtime behavior |
| --- | --- |
| position, size, orientation, scale | Determines widget geometry and inherited placement |
| spriteType, quadTextureSprite, frame | Resolves an installed or mounted GFX sprite and selects a horizontal frame |
| mercator_backdrop | Resolves an independent background sprite, retaining its GFX borderSize as scalable edges and corners |
| font, buttonFont, format | Resolves a bitmap face and text alignment; the Windows backend can draw a fallback face |
| text, buttonText | Supplies literal fallback text in the Mercator layout |
| mercator_binding | Connects the widget to a named runtime value |
| mercator_action, mercator_argument | Connects a visible widget to a registered action, including the target of open_page |
| mercator_when | Shows a widget when a registered condition is true |
| mercator_style | Selects a surface, sprite placement, typography or a reusable button treatment |
| mercator_tooltip | Supplies delayed help for an actionable control |

The campaign inspector exposes country_name, inspector_title, inspector_context, inspector_history, inspector_toggle, and terrain_toggle. Actions include inspect, inspect_owner, map_modes, terrain, fit, calendar, and back. See [province inspection](PROVINCE_INSPECTION_UI.md) for the individual province and flag bindings. Conditions include province_selected, terrain_available, country_inspector, and province_inspector. Adding a new binding or gameplay action requires engine support. Any number of widgets in a loaded window can reuse an existing binding, including after changing the window's hierarchy.

A mercator_campaign root with mercator_style set to dock places its windows relative to the campaign viewport. The optional root width limits its horizontal range. Child containers with style surface establish floating window backings and input bounds. Gaps pass pointer input through to the map. Existing explicit-size roots still render as one floating window. Declaration order determines painting and hit priority.

The runtime has surface and parchment window styles, medallion for button badges, shield for masked flags, and cover to fill a rectangle with a cropped illustration. The default windows reference the [installed campaign sprites](INSTALLED_CAMPAIGN_ART.md) and draw with their original dark textures. The paper_body, paper_ink and paper_caption styles use dark text over parchment. Tooltips reuse the delayed action help, with the action name and its icon when present.

The realm_tax, realm_production and realm_manpower bindings sum the player country's imported province development. They are separate from province_tax, province_production and province_manpower. The player_flag and inspector_flag bindings track the active country and inspection subject separately. The province_landscape binding resolves a local combat-terrain illustration by the original SDK terrain identifier. Available conditions include archive_inspector, province_nonland and province_landscape_available.

Tab and Shift+Tab visit actionable controls. Enter activates the focused control. Mouse clicks use painted order and clip bounds. Wheel input over a campaign list scrolls its direct children inside the viewport. Existing mouse picking remains outside UI hit regions.

## Layers and assets

The SDK supplies directory-based overrides and replace_path filtering. Synthetic fixtures exercise the same ordered resolver with open-source test data. The engine reads active GFX documents and stock fonts locally. Horizontal sprite sheets and single-page, byte-indexed bitmap font metrics are supported. The installed campaign minimap reads its original parchment image and frame. The outliner uses local artwork and imported diplomacy and leader records. Its camera movement uses the real world state, and its zoom and map-mode slot positions come from the installed minimap panel definition.

The general layout and input primitives reside in src/gui/gui_layout_runtime.hpp. The Victoria II GUI and Mercator share the anchor calculation in src/gui/gui_layout_types.hpp. EU4 parsing resides in src/extension/eu4_ui_parse.hpp. The Windows preview delegates rectangle placement, atlas arithmetic, hit order, focus, and font metrics to those primitives. The Mercator-specific campaign bindings are attached to the gameplay data in the Windows preview.

## Verification

    cmake --build build-engine --config Release --target mercator_ui_runtime_tests Alice
    ctest --test-dir build-engine -C Release -R "^mercator_(ui_runtime|gpu_eu4_interface|gpu_eu4_external_ui)$" --output-on-failure
    python tests/verify_external_ui_layout.py build-engine/preview-test

The standalone executable requires neither a local game installation nor a graphics context. The installed-game tests verify the calendar, foreign-province inspection, capture scaling, selection, minimap drag boundaries, camera zoom, map-mode buttons, and externally positioned controls.

At 3440×1440, the external fixture moved the inspector control from (135, 1384) to (472, 504). The same build verified framebuffer changes at 1100×590, 1920×1080, and 2560×1440. The standalone fixture and ten synthetic or vanilla OpenGL checks passed. The default UI run reached ready in 2.19 seconds with a 319 MiB peak working set across world import and the test captures.

The 3440×1440 native campaign reference confirms the top-left realm display, upper-right clock, and lower-right minimap. The Mercator capture uses a different camera and player country. Its lower-left province window and adjacent ledger follow the supplied design. Treasury, construction, recruitment, and live diplomatic tasks have no simulated state in this preview.

Native graphical scripting, arbitrary animation effects, multi-page and Unicode bitmap fonts, full localization substitution, native scrollbar themes, hot reload and automatic window discovery remain open. The campaign includes four read-only [management pages](CAMPAIGN_MANAGEMENT_UI.md). The opening lobby, complete topbar, and management simulation still need their own state and action bindings. Archive and launcher-playset override behavior depends on future SDK support.
