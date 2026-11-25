# EU4 map object compatibility

Mercator loads loose assets from the resolved local installation and its enabled directory layers. The static preview reads entities, mesh bindings and instances, then submits the visible models through the existing OpenGL mesh batch. The original province raster remains authoritative for selecting the ground under a model.

## Meshes and materials

The adapter in `src/extension/eu4_preview_pdx.hpp` reads the binary PDX mesh stream. It validates section lengths and triangle indices, then uploads positions, normals, tangents, both supported UV channels and mesh-part DDS references. The preview interprets diffuse, normal and packed reflectivity channels. The tree path uses alpha cutouts, authored mesh levels and a separate tint UV. Static scenery uses the current opaque material. General transparency, particle effects, variant material overrides and native cast shadows remain open.

Mesh and texture lookups both follow the SDK layer order. A DDS resolves from the mesh's logical game directory, even when the mesh itself comes from a lower layer. The asset adapter normalizes backslashes in quoted `gfx` paths before handing the text to the pinned parser. With the unadapted parser, single backslashes disappear and a valid binding such as the desert skeleton fails to resolve.

## Historical sites

The country definition's graphical culture selects the city center, coastal port and historically dated fort models from the stock building registry. The adapter verifies city anchors against their province and ports against the coastal adjacency, then applies the authored city and port yaw. The old fort preview sampled terrain height at the city and subsequently moved the mesh north. The renderer now samples height at the fort's displayed position. The approximate northward separation, building footprints, city sprawl and the native fort anchor rules remain open. The Sites controls retain the optional province and capital markers for inspection.

## Ground decorations

The adapter reads the `ambient_object` filename declared in `map/default.map`. It indexes named `.asset` entries from `gfx/entities` and `.gfx` mesh bindings from `interface/assets` in resolved layer order. The last visible named definition wins, and short clone chains are followed. A stock placement file is suppressed if the province raster comes from a different layer. An independently supplied placement file can decorate the underlying map.

A group’s `type` selects the entity. The stock pyramids and desert skeleton objects reuse an unrelated per-instance name, so resolving by that name produced the wrong model. Each placement uses east, up, north and converts north to top-origin map coordinates. The authored vertical value is treated as an offset from the sampled ground. The input yaw is in degrees, and the group scale multiplies the binding scale. Exact duplicate transforms are coalesced. The close map layer uses frustum and viewport culling and shares the draw batch with buildings and trees. It is skipped in diagnostic map modes.

The current subset covers stationary, initially visible ground placements with zero pitch and roll. Wildlife and windmill animation, waterborne decorations, map frames, scenario-triggered visibility and DLC archive discovery or authorization remain open. The installed rig diagnostics still validate geometry, CPU animation sampling and attachment transforms independently of this static GPU path.

## Verification

The synthetic GPU suite exercises quoted Windows paths, ground coordinates, degree rotation, and exclusion of animated, hidden and malformed entries. The installed GPU suite checks the Pyramids of Giza in Cairo and a desert skeleton in Kalahari, verifying source transforms, mesh upload, framebuffer contribution and the original province IDs. The native 1444 lobby provided a qualitative reference for Cairo and Alexandria city centers, flanking forts and port orientation. A legacy-test error dialog covered part of the native view, and exact landmark placement and scale comparisons remain open.

Set `MERCATOR_GROUND_CAPTURE=1` with `--eu4-map-parity` to render the same camera with the ground layer enabled and disabled in Cairo and Kalahari. It writes `ground-objects.tsv` with batch and GPU timing. With `--eu4-map-mod` and a capture path, the same option checks a mod-supplied landmark and captures its framebuffer contribution. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).
