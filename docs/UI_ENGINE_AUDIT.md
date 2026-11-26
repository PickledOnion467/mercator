# Mercator UI engine audit

The UI branch starts at the compiled map checkpoint e7a75ef. Eight synthetic and vanilla OpenGL tests passed at that checkpoint. The existing map preview and deployment remain available. SDK revision cfcdf6b97646281e1ef9b719b9faccc657c8a4c5 supplies the scenario snapshot.

| Existing layer | Reuse and compatibility work |
| --- | --- |
| Windows preview and Alice OpenGL | Existing window, camera, picking, OpenGL context, shader compiler, DDS loader, and framebuffer capture. The preview panel composites into the same framebuffer in one final quad. |
| Alice GUI elements and graphics | Generic windows, containers, event probes, buttons, text layout and quad primitives are available. The standard GUI loop and higher-level widgets access Alice game state, Victoria II localization, and scenario setup. A Mercator adapter will need to separate those dependencies. |
| Alice GUI parsing | GUI/GFX parsing covers the Victoria II widget vocabulary. The UI prototype reuses the pinned SDK's ordered parser to resolve selected EU4 names by ancestor and preserves source diagnostics for ambiguous matches. It has no full EU4 widget construction path. |
| Preview histories and map | The country list queries the 1444 SDK snapshot for named countries with territorial ownership. Clicking map land selects its owner without refocusing the camera. Clicking the list locates the capital. Profile fields and development totals come from history data. |
| Input and graphics | The UI consumes its own buttons, wheel and context input; map inputs elsewhere take the existing path. The panel texture is refreshed on changes in layout, selection, calendar or hover. The scenario date uses the installed vic_18 bitmap atlas when its glyphs are available. Other Unicode text uses Windows rasterization. English country terms use installed localization where matching keys exist. |

To use the preview, pass the engine source/asset root and the vanilla EU4 root to the Release executable.

    Mercator.exe --eu4-map-ui ASSET_ROOT EU4_ROOT

The optional final BMP path selects the hidden regression/capture mode. The default captures cover 1920×1080 at 100%, 2560×1440 at 125%, 3440×1440 at 150%, and the default 1100×590 window. Use the mercator_gpu_eu4_interface CTest in an engine build configured with MERCATOR_GPU_TESTS and MERCATOR_EU4_TEST_DATA.

This section records the original country-selection milestone. The [current GUI runtime](EU4_GUI_RUNTIME.md) documents the campaign preview and the shared definition loader.

The first screen uses Mercator's own layout and identity with selected installed EU4 artwork. Country selection, mouse wheel, map fitting, terrain switching, and the preview calendar and speed are operational. The campaign control is disabled and has a delayed explanatory tooltip. The engine still needs bookmark changes, main menu and back navigation, a full province panel and in-game HUD, generic anchoring and widget construction, rich tooltips, localized text substitutions, DLC/UI override verification, and the other game windows. No campaign systems are started by this preview.

## Verified first milestone

The installed-map UI regression exercised the actual OpenGL framebuffer and Windows message dispatch. It checked both directions of map/list selection, the installed English flag, resolved DDS sprites, the bitmap date font, wheel and click isolation, calendar start and pause, and the disabled campaign control. France's captured 1444 summary used 20 owned provinces and 252 development directly from the snapshot.

One Release run reached the ready point in 2.53 seconds. The UI regression's working set after the four captures was 284 MiB, with a 298 MiB peak for the process. These measurements include SDK import, map rendering resources, and the UI. DPI values were applied to the offscreen layout test.
