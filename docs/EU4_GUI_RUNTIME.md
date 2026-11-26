# EU4 GUI definition compatibility

The Windows world preview loads ordered Clausewitz GUI and GFX data through the pinned SDK. The widget model stores names, source lines, parent indices, subtree ranges, dimensions, orientation, sprite and font names, text keys, and tooltip keys. Scoped bindings distinguish identical names in different containers. Unsupported named elements remain in the tree so their position and hierarchy are available for future adapters.

Alice's generic GUI supplies the orientation and alignment enums and the reference behavior for edge-relative origins. Its standard window factory and mouse probe use Victoria II localization, global UI definitions, and concrete gameplay classes. The preview shares one widget layout and hit-test path across its independent EU4 bindings. The existing Windows canvas supplies glyph fallbacks and uploads the panel through Alice's OpenGL context.

## Running the campaign preview

    Mercator.exe --eu4-map-ui ASSET_ROOT EU4_ROOT

Choose a historical country, then select Enter campaign preview. The calendar starts paused. The date and speed panel sits flush against the top and right client edges in country selection and during the campaign. The campaign minimap and map-mode buttons sit against the bottom and right client edges. Click the date to toggle pause, and use plus or minus to select speeds 1–5. Speeds 1–4 are timed. Speed 5 skips the timer and advances up to eight preview days per window update so input and rendering can run between batches. Map clicks inspect provinces without changing the campaign country. The country inspector shows the starting snapshot. Map Modes opens the existing diagnostic selector. Escape returns to country selection.

The selected country stays in the imported 11 November 1444 scenario. Calendar advancement has no economy, diplomacy, military, government, or Victoria II simulation tick. The UI displays data available from the historical snapshot.

For directory-based UI overrides, pass one or more layer arguments, in low-to-high priority order.

    Mercator.exe --eu4-map-ui ASSET_ROOT EU4_ROOT --layer DESCRIPTOR PAYLOAD

The pinned SDK resolves replacement directories and overriding copies of the imported GUI and GFX files. The sprite registry follows its file ordering for cross-file names. The earlier instruction to suspend mod testing still applies. DLC pack activation, archive mounting, and native duplicate-symbol semantics remain unverified.

## External GUI layouts

The campaign inspector now loads a separate layout. See [External Mercator interface layouts](EXTERNAL_INTERFACE_LAYOUTS.md) for the supported fields, binding names, and independently authored replacement fixture.

## Current coverage

- The runtime imports frontend, speed controls, topbar, province view, country view, menu bar, and minimap-panel documents. GFX declarations are resolved across the installed interface directories. The installed speed controls supply positions, dimensions, artwork and text alignment to the shared clock in both screens. The country list, side panels and overall composition use the Mercator shell.
- The rendering path supports clipped bounds, left/right/center anchors, display scaling, declaration-order compositing and reverse-order pointer hits. The active buttons support hover, pressed and disabled visuals. Country lists retain bounded scrolling. The installed bitmap font supplies the date glyphs on both screens. General font mappings, localization substitutions, sprite slicing and animation remain open.
- The campaign province inspector shows the province name, owner and controller when available, classification, terrain, regional membership, culture, religion, development and trade goods. Its [province and owner inspection bindings](PROVINCE_INSPECTION_UI.md) use localized snapshot data and active preview ownership. Installed province and country documents remain available for more widget bindings. The installed minimap is interactive. Government, Diplomacy, Economy, and Military have [read-only campaign pages](CAMPAIGN_MANAGEMENT_UI.md). Full country and province widget hierarchies and management simulation remain open.
- The regression covers nested parsing, repeated names under separate parents, scaled anchor arithmetic, clipping, cross-sprite loading, both directions of selection, campaign entry and return, stable upper-right clock placement and input on both screens, and the active country staying fixed during foreign province inspection. It captures 1920×1080, 2560×1440, 3440×1440 and 1100×590 at several layout DPI settings.

The validated Release build ingested seven GUI documents and 6,619 named sprite definitions without source parse diagnostics. One run reached ready in 2.09 seconds and recorded a 303 MiB peak working set across map import, OpenGL resources and the UI captures. All nine synthetic and vanilla OpenGL tests passed.

## Native comparison

The local comparison pairs the saved native 11 November 1444 lobby capture with an OpenGL render at the same 3440×1440 viewport. Native EU4 places bookmarks and date on the upper left, country details on the upper right, and the entry action at the lower right. Mercator uses its left rail for country selection and keeps the clock in the upper right on both screens. The two captures use different cameras and countries. An unrelated desktop dialog overlays the center of the saved native frame. The native campaign reference places the clock at the upper right and includes resource indicators and an outliner. Mercator places the supported clock controls in the upper-right corner and uses their authored child offsets.
