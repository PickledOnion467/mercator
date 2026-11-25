# Lighting and materials

Mercator derives the preview's sun direction from resolved `common/defines.lua` and the two diffuse profiles from `gfx/FX/constants.fxh`. The loader reads literal numeric assignments and `float3` declarations. Absent or invalid values use the stock defaults. It does not execute Lua or shader source. Merged launcher define fragments and computed shader expressions still need support.

## Shared light

The installed direction represents incoming light. It is negated and normalized once to obtain a vector toward the sun in east, up, north axes. The inspected stock direction resolves to approximately `(0.667, 0.667, -0.333)`. The projection uses east, south, up, so the mesh eye vector is transformed before lighting. Both diffuse profiles use a squared half-Lambert response. The map profile has zero ambient and intensity 1.5. The object profile uses ambient 0.2 and intensity 1.2. In the inspected installation both diffuse light colors are white. Each OpenGL program receives the same profile at initialization.

- Land uses the installed geographic color, world normals, and indexed diffuse and normal detail. The main and detail normal textures encode east, north, and up in RGB. Their decoded normals are composed in a terrain tangent frame. Diffuse alpha remains a tile-blend weight. The political mode keeps geographic light beneath the historical color and occupation mask. [Terrain sampling](TERRAIN_RENDERING.md), [political map rendering](POLITICAL_MAP_RENDERING.md).
- Water shares the sun and eye vector for slope shading and highlights. It retains the animated normal, cubemap, and depth-dependent color material. The installed water shader also uses screen refraction and a narrower highlight. Those are still open. [Water validation](WATER_ANIMATION_VALIDATION.md).
- Rivers use the object diffuse term evaluated on the installed geographic normal at the center of each ribbon segment. The width and alpha still come from the current raster-derived river strokes. Installed riverbed and surface normals, animated glints, and terrain-aware riverbed refraction remain open.
- City, port, and fort surfaces read albedo, tangent-space normal, and packed reflectivity when available. The highlight follows the eye and sun. Specular alpha encodes intensity. Packed RGB channels are separate tint masks in the inspected native material, and their mesh-specific tinting remains open. The two inspected stock western fort masks had mean alpha values of 15.1 and 3.6 on the 0–255 scale.
- Trees apply the installed tint atlas as an overlay, use the same object light, and retain their own normal orientation and alpha cutout. The tree effect uses the opposite bitangent cross-product order from the standard mesh effect, whose normal unpacking also flips green. The shader handles both conventions. The tree and terrain passes share an authored seasonal colormap and climate-based snow. The land and animated water passes also use geographic seasonal color balance. Distance fog remains open. [Vegetation rendering](VEGETATION_RENDERING.md), [seasonal rendering](SEASONAL_RENDERING.md).

## Color transfer

The sampled stock terrain atlases are legacy BC3 DDS, and the stock surface colormaps and water cubemap are legacy BC1 DDS. Those headers carry no sRGB tagging. The inspected effects operate on texture samples directly. The native executable's texture creation and present-time color transfer are unverified.

Mercator uses the existing normalized texture samples and explicit disabled framebuffer sRGB conversion for this presentation pipeline. Palette bytes, texture masks and normals keep their authored numerical values. A blanket sRGB decode would misinterpret numeric masks and normals. A linear-light color pipeline would need explicit transfer for each color asset and coordinated changes at composition and presentation. See the color encoding and framebuffer conversion rules in the [OpenGL 4.6 specification](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf).

## Evidence and limitations

The live 11 November 1444 lobby near Treviso, Friuli and Venezia showed pronounced roof and wall separation, narrow highlights across river segments, and pronounced coastal reflection. The native view is qualitative. The scene was not captured with an identical lens and preset.

The synthetic OpenGL regression checks diffuse response, ambient, axis and normal conversions, alpha reflectivity, directional specular response and byte readback with sRGB conversion disabled and enabled. A shader RGB value of `(.50, .25, .75)` reads back near `(128, 64, 191)` with conversion off and `(188, 137, 225)` with conversion on for an sRGB attachment. Capture manifests include the actual attachment encoding and conversion state. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).

The original lobby also renders cast shadows and atmospheric fog. The shared lighting profile does not provide these effects. The field of view, distance fog, model placement, screen-space refraction, and exact color match still need native paired verification.

The vanilla Release GPU suite passed all three tests. The stock WGL window and both offscreen captures reported linear attachments and disabled sRGB conversion. The installed Anbennar layer retained five verified historical capital colors and IDs. A synthetic directory layer replaced the two lighting files and resolved a different sun direction in the mod preview's own report. See [Rendering benchmarks](RENDERING_BENCHMARKS.md).
