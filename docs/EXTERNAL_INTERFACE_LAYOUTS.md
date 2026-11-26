# External Mercator interface layouts

The campaign inspector is loaded from a GUI definition at startup. The application chooses the file in this order.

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
| font, buttonFont, format | Resolves a bitmap face and text alignment; the Windows backend can draw a fallback face |
| text, buttonText | Supplies literal fallback text in the Mercator layout |
| mercator_binding | Connects the widget to a named runtime value |
| mercator_action, mercator_argument | Connects a visible widget to a registered action, including the target of open_page |
| mercator_when | Shows a widget when a registered condition is true |
| mercator_style | Selects card, button, tab, accent, or wrapping body presentation |
| mercator_tooltip | Supplies delayed help for an actionable control |

The campaign inspector exposes country_name, inspector_title, inspector_context, inspector_history, inspector_toggle, and terrain_toggle. Actions include inspect, inspect_owner, map_modes, terrain, fit, calendar, and back. See [province inspection](PROVINCE_INSPECTION_UI.md) for the individual province and flag bindings. Conditions include province_selected, terrain_available, country_inspector, and province_inspector. Adding a new binding or gameplay action requires engine support. Any number of widgets in a loaded window can reuse an existing binding, including after changing the window's hierarchy.

Tab and Shift+Tab visit actionable controls. Enter activates the focused control. Mouse clicks use painted order and clip bounds. Wheel input over a campaign list scrolls its direct children inside the viewport. Existing mouse picking remains outside UI hit regions.

## Layers and assets

The SDK supplies directory-based overrides and replace_path filtering. Synthetic fixtures exercise the same ordered resolver with open-source test data. The engine reads active GFX documents and stock fonts locally. Horizontal sprite sheets and single-page, byte-indexed bitmap font metrics are supported. The installed campaign minimap reads its original parchment image and frame. Its camera movement uses the real world state, and its zoom and map-mode slot positions come from the installed minimap panel definition.

The general layout and input primitives reside in src/gui/gui_layout_runtime.hpp. The Victoria II GUI and Mercator share the anchor calculation in src/gui/gui_layout_types.hpp. EU4 parsing resides in src/extension/eu4_ui_parse.hpp. The Windows preview delegates rectangle placement, atlas arithmetic, hit order, focus, and font metrics to those primitives. The Mercator-specific campaign bindings are attached to the gameplay data in the Windows preview.

## Verification

    cmake --build build-engine --config Release --target mercator_ui_runtime_tests Alice
    ctest --test-dir build-engine -C Release -R "^mercator_(ui_runtime|gpu_eu4_interface|gpu_eu4_external_ui)$" --output-on-failure
    python tests/verify_external_ui_layout.py build-engine/preview-test

The standalone executable requires neither a local game installation nor a graphics context. The installed-game tests verify the calendar, foreign-province inspection, capture scaling, selection, minimap drag boundaries, camera zoom, map-mode buttons, and externally positioned controls.

In the 3440×1440 capture, the independently authored replacement moved the inspector control from (310, 565) to (472, 504). The same test verified framebuffer changes at 1100×590, 1920×1080, and 2560×1440. The standalone fixtures and ten synthetic or vanilla OpenGL checks passed. The two UI runs each reached the ready point in about 2.1 seconds, with about 304 MiB peak working set including the world and graphics.

Native graphical scripting, arbitrary animation effects, multi-page and Unicode bitmap fonts, full localization substitution, native scrollbar themes, hot reload and automatic window discovery remain open. The campaign includes four read-only [management pages](CAMPAIGN_MANAGEMENT_UI.md). The opening lobby, complete topbar, and management simulation still need their own state and action bindings. Archive and launcher-playset override behavior depends on future SDK support.
