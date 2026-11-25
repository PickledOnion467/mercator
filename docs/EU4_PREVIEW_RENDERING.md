# EU4 preview rendering

The preview keeps the compact province raster as its source for selection and ownership. The visible coastline can differ from the pick raster near a chamfered corner by a fraction of a source texel. Mouse input continues to identify the original province.

The fill shader and border pass use the same four-cell contour rule. Distinct province, international, coast and sea lines use screen-space widths and analytic coverage. Borders follow the horizontal wrap seam. The geometry is built once in 128-texel tiles and batched by line type with visible tile culling. Press **B** to toggle the outlines. At world scale the preview suppresses province and sea lines to keep ownership legible.

Upstream Project Alice traces province and coastline sections from its raster and sends separate line geometry to the renderer. Its [border source](https://github.com/schombert/Project-Alice/blob/main/src/map/map_borders.cpp) served as the architectural reference. The preview uses its own contour and screen-space coverage, with no upstream merge.

**Terrain** or **M** crossfades between political fill and the installed land and water colormaps in 180 ms. Rivers use a filtered coverage texture derived from the installed river raster and gain detail with zoom. This pass uses colormaps and raster river coverage. Shader terrain material reconstruction and river flow remain open.

Set `MERCATOR_WATER_COLOR` to a quoted `#RRGGBB` value to tint the water. Set `MERCATOR_WATER_SHADE` to a value from 0 to 1 to control the installed water colormap's contribution in terrain mode. Invalid values use defaults. The country label pass favors the selected country. At lower zoom it prefers land inside the capital-connected component of each country's territory. It scales text with zoom and DPI and tries alternate anchors to avoid overlapping labels.

The CTest checks compare actual framebuffer colors, verify the outline toggle on both sides of a synthetic border, and test installed-world picking, water tint and the reversible terrain fade. The optional window captures share the same camera positions across versions.

## Windows Release comparison

The same 5632 by 2048 installed EU4 map and camera checks ran on OpenGL 4.6 with an AMD Radeon RX 9070 GRE. The driver was 26.11.2.261114. These are individual capture runs.

| Metric | Interactive tag | Graphics and interface update |
| --- | ---: | ---: |
| Import locally installed world data | 1.49 s | 1.59 s |
| Ready to draw | 1.79 s | 1.93 s |
| Political draw, mean of 60 synchronized frames | 0.35 ms | 0.49 ms |
| Peak process working set | 209 MiB | 212 MiB |

The frame measurement uses the world view with the optional site and text overlays disabled. Peak working set includes the earlier checks in each run. Both OpenGL tests passed three consecutive launches each; all six pinned SDK CTests passed. The 91-test engine suite reproduced the six existing failures.

## Local building models

Enable **Sites** and zoom in to load the installed city, fort and port models visible in the viewport. Press **O** to toggle between the close-up mesh layer and the existing diagnostic site symbols. City models use the base city variant for each graphical culture. Fort models use dated fort levels and are offset slightly from city models for visibility. Material support covers diffuse texture plus vertex normals. Normal maps, shader-specific material masks, attached props and animation remain open. Geometry and textures are loaded on first use and shared by matching model instances.

The GPLv3 [IO PDX Mesh format reference](https://github.com/ross-g/io_pdx_mesh/blob/master/pdx_data.py) informed inspection of the binary format. Mercator's bounded C++ reader has no Blender, Maya or Python dependency. Runtime checks use the installed files and retain no game assets in Git.

In **Terrain** mode, the same model pass places static trees and foliage from the installed indexed tree map. **V** toggles foliage. The preview maps the lower-resolution raster to normalized world coordinates, clips placements to land, and chooses a deterministic instance rotation. It does not yet reproduce original foliage density, season tint or wind.
