# EU4 preview rendering

The preview keeps the compact province raster as its source for selection and ownership. The visible coastline can differ from the pick raster near a chamfered corner by a fraction of a source texel. Mouse input continues to identify the original province.

The fill shader and border pass use the same four-cell contour rule. Distinct province, international, coast and sea lines use screen-space widths and analytic coverage. Borders follow the horizontal wrap seam. The geometry is built once in 128-texel tiles and batched by line type with visible tile culling. Press **B** to toggle the outlines. At world scale the preview suppresses province and sea lines to keep ownership legible.

Upstream Project Alice traces province and coastline sections from its raster and sends separate line geometry to the renderer. Its [border source](https://github.com/schombert/Project-Alice/blob/main/src/map/map_borders.cpp) served as the architectural reference. The preview uses its own contour and screen-space coverage, with no upstream merge.

**Terrain** or **M** crossfades between political fill and the installed land and water colormaps in 180 ms. Rivers use a filtered coverage texture derived from the installed river raster and gain detail with zoom. This pass uses colormaps and raster river coverage. Shader terrain material reconstruction and river flow remain open.

Set `MERCATOR_WATER_COLOR` to a quoted `#RRGGBB` value to tint the water. Set `MERCATOR_WATER_SHADE` to a value from 0 to 1 to control the installed water colormap's contribution in terrain mode. Invalid values use defaults. The country label pass favors the selected country. It places other names inside their territory at lower zoom, scales text with zoom and DPI, and tries alternate anchors to avoid overlapping labels.

The CTest checks compare actual framebuffer colors, verify the outline toggle on both sides of a synthetic border, and test installed-world picking, water tint and the reversible terrain fade. The optional window captures share the same camera positions across versions.
