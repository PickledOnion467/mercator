# Graphical mod compatibility

The Windows preview reads vanilla and explicit unpacked directory layers through the pinned SDK at `cfcdf6b`. Supply one `--layer DESCRIPTOR DIRECTORY` pair for each enabled mod in dependency and priority order. Later layers take precedence. The SDK checks dependencies and honors `replace_path`. The running preview obtains the map, terrain, history, flags, fonts, named ambient asset definitions and mesh textures through this resolver.

For an authored ground decoration, the active map configuration selects the placement file. Scene coordinates use the resolved bitmap dimensions and the resulting province ID is verified against that bitmap. Stock positions are suppressed for a replacement raster unless a layer supplies a placement file. Model texture lookups use logical asset paths, so a higher layer can replace an individual DDS while leaving the lower layer's geometry in use.

## Verified scenarios

The Anbennar capture exercised all 21 map views at one camera. The religion framebuffer matched the installed Regent Court color in province 67, and the three development views matched its base values. A color-only fixture demonstrated higher-layer religion palette precedence and preserved the political framebuffer. [Static map modes](MAP_MODE_SUPPORT.md).

The installed Workshop Anbennar map resolved 78 stationary ground placements under the current support rules. The renderer uploaded the mod's `ED_Temple.mesh` and rendered its material in Eduz-Vacyn (631). With the layer disabled at the same camera, the model pixels disappeared. Picking returned 631 with the layer active. The standard mod preview also checked five historical capital IDs and colors against the snapshot.

The local texture fixture adds only a 4×4 test DDS at the pyramids' diffuse path. Both runs resolve the same base mesh and original province ID. In the center sample, the override added 918 magenta pixels where the stock material produced zero. The sample with the ground layer hidden was unchanged. This verifies a texture-only override in the rendered framebuffer.

The engine's pinned resolver currently requires unpacked mod layers. Launcher playsets, archived mods and mounted DLC, arbitrary-size total conversions, nonstandard mesh material paths and broader scene types have separate gaps. [Model compatibility](MODEL_COMPATIBILITY.md), [visual regression tests](VISUAL_REGRESSION_TESTS.md).
