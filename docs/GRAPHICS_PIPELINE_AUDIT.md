
# Mercator graphics pipeline audit

Baseline `55f62d7`. Preserve the engine branch, preview tags, pinned SDK `cfcdf6b` and separate read-only installations. The master milestone requires native-game visual comparisons and animated evidence in addition to functional tests. This audit separates behavior confirmed by code, measured output, and qualitative observation.

## Runtime path

1. `eu4_preview_import.hpp` passes ordered directory mounts to SDK `DataFiles` and imports the 1444 snapshot. Anbennar and vanilla already render. The catalog delegates most graphical lookup to the same overlay. Mesh material siblings currently follow the selected mesh directory. The engine does not enumerate native DLC graphic selection.
2. `world_preview_win.cpp` obtains assets from the catalog, limits DDS file bytes and calls the shared Alice DDS decoder in `texture.cpp`. Flags use STB image decoding. Indexed height and terrain, province colors, river data, and PDX models follow separate decoders. Loader success does not establish channel or usage parity.
3. Alice uploads the compact province raster with nearest sampling. Government sprites and country flags go to the existing native controls. `world_preview_relief.hpp` uses an indexed height BMP, calculates a coastline reference and uploads the derived floating geometry grid and smaller bed map. `world_preview_mesh_win.hpp` reuses buffers and instancing for source model sections.
4. `world_preview_map_glsl.hpp` draws a wrapped triangle strip into the window back buffer, with relief, political palette, terrain atlases, bed, geographic water color and wave inputs bound explicitly from the preview. Boundary batches, models, glyphs and the optional visibility layer composite onto it. The raster remains authoritative for picking.
5. `run_world_preview` handles Win32 messages, advances the calendar and visual time, draws, and presents with `SwapBuffers`. The hidden parity harness runs fixed shader time. The old water GPU test edited the time field directly before a second readback. That test proved sensitivity at a coarse interval. It missed almost imperceptible output in actual successive presented frames.

## Component assessment

| Component | Assessment at baseline | Evidence | Unresolved behavior |
| --- | --- | --- | --- |
| Province identity and picking | Fully data-driven; functionally verified | Original bitmap, 1444 import and recorded IDs across zoom, wrapping and elevated Alps | Native projection picking under matched angles. |
| Elevation | Partly asset-driven | Height data, displaced strip, analytic inverse and Alpine tests | Stock projection/view distance and displacement calibration. |
| Terrain | Partly asset-driven | Installed diffuse/normal atlas and terrain categories, visible close-up material differences | Native material blend, correct mip/filter interpretation, climate and seasonal use. |
| Political color and borders | Mixed asset-driven and approximate | Political terrain luminance, unpainted land and occupations use installed resources. Close curves share geometry with fill, with asset-driven international ribbons and runtime selection outlines. | Exact native border slot mapping, individual junction materials and camera-dependent appearance. [Political map rendering](POLITICAL_MAP_RENDERING.md), [borders and coastlines](BORDER_RENDERING.md). |
| Water | Partly asset-driven | Installed noise changes the live framebuffer almost entirely by one channel step at the initial sampling intervals. The source normal bitmap is constant. | Reflections, contrasting normals and depth-aware compositing. Original shoreline profile and actual native clock scale are open. |
| Rivers | Partly asset-driven | Source river masks inform geometry verified around the Seine and other known rivers. | Uses colored strokes. Native river texture, depth, lighting, all source categories and mouth transitions are pending. |
| Vegetation | Partly asset-driven | Uses indexed placement, selected installed meshes, secondary UV tint and instancing | Gray foliage still appears. Density, declared material channels, seasonal tints and LOD need larger reference tests. |
| Sites and decorations | Partly asset-driven, placeholders present | Selected city, fort and port meshes appear. Model draws are regression-tested. | Markers remain for missing/unsupported models or below the mesh zoom threshold. Native attachments, ambient art and broader graphical cultures remain open. |
| Country labels | Partly asset-driven | Installed glyph atlas, localized names and ownership sampling are active. Vanilla uses the installed shader’s mip filtering and bias. | Native size ratios, curves, full containment, glyph effects and collision comparisons. |
| Camera | Approximation with verified interaction | Flat isotropic projection with bounded elevation shear and wrapping. Cursor and resizing tests pass. | Native perspective, tilt coordinates, screen geometry and matched zoom at common resolutions. |
| Visibility | Synthetic renderer-only fixture | Palette mask overlays three states with an explicit clear operation. | Native FoW resources, transitions and simulation input. |
| Mod graphics | Partly asset-driven | Installed Anbennar renders and five historical capital samples pass | Multi-mod, DLC, archive/playset selection and separate texture overrides beside a mesh. |
| Presentation and performance | Enabled at runtime; partially measured | Live Win32 render loop presents the draw with a real clock. Existing screenshots use small fixed internal frames. | Matched viewport benchmarks including full frame pacing and dedicated GPU memory. |

The main texture decoder had a hard cubemap rejection at this checkpoint. The diffuse/normal atlas paths preserve supported BC storage, with CPU decoding for selected partial base block cases. The DDS path does not yet cover all DX10 shapes or color-space flags. Texture source formats and material-role evidence are recorded in [the asset inventory](EU4_GRAPHICAL_ASSET_INVENTORY.md).

## Native comparison boundary

The original local vanilla lobby was inspected at 3440×1440 on 11 November 1444. Western Mediterranean, Atlantic approaches and Black Sea water had a broad slate-blue base, fine moving surface grain and a narrow, pale shallow transition. The stock screenshot also showed curved territorial labels, muted political tint and much softer regional terrain blending. The reference viewport included the native lobby UI and used a different camera. It is a qualitative reference and does not establish matched color or timing. Installed screenshots and proprietary assets stay outside source control.
