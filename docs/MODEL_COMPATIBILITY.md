# EU4 map object compatibility

Mercator loads loose assets from the resolved local installation and its enabled directory layers. The static preview reads entities, mesh bindings and instances, then submits the visible models through the existing OpenGL mesh batch. The original province raster remains authoritative for selecting the ground under a model.

## Meshes and materials

The adapter in `src/extension/eu4_preview_pdx.hpp` reads the binary PDX mesh stream. It validates section lengths and triangle indices, then uploads positions, normals, tangents, both supported UV channels and mesh-part DDS references. The preview interprets diffuse, normal and packed reflectivity channels. The tree path uses alpha cutouts, authored mesh levels and a separate tint UV. Static scenery uses the current opaque material. General transparency, particle effects, variant material overrides and native cast shadows remain open.

Mesh and texture lookups both follow the SDK layer order. A DDS resolves from the mesh's logical game directory, even when the mesh itself comes from a lower layer. The asset adapter normalizes backslashes in quoted `gfx` paths before handing the text to the pinned parser. With the unadapted parser, single backslashes disappear and a valid binding such as the desert skeleton fails to resolve.

## Historical sites

The country definition's graphical culture selects the city center, coastal port and historically dated fort models from the stock building registry. The adapter verifies city anchors against their province and ports against the coastal adjacency, then applies the authored city and port yaw. The old fort preview sampled terrain height at the city and subsequently moved the mesh north. The renderer now samples height at the fort's displayed position. The approximate northward separation, building footprints, city sprawl and the native fort anchor rules remain open. The Sites controls retain the optional province and capital markers for inspection.

## City sprawl (first version, 2026-11-27)

EU4 builds each city from three parts:
- a culture's city centre (`<culture>_city_0`-`3`; `city_0` and `city_1` share a mesh in `interface/assets/buildings.gfx`);
- sixteen houses (`<culture>_house_<tier>_<variant>`, tiers 1-4, variants 1-4);
- the culture-independent development buildings (`tax_`, `production_` and `manpower_building_01`-`04`).

All eight stock graphical cultures define the full set. `defines.lua` has only `CITY_SPRAWL_AMOUNT = 3.0` and draw distances. The selection and placement rules are compiled into `eu4.exe` (`provincegraphics.cpp`) and have not been read.

The first version uses estimates from one live 1445 view of Aragon at about 22 px per texel. In that view, cities of total development 7, 9, 10, 14 and 15 showed about 12, 15, 20, 30 and 35 houses within about 1-2 texels of the centre, and a single large building appeared only at Valencia, Barcelona and Zaragoza. `preview_sprawl_rules` in `eu4_preview_model_definitions.hpp` holds every estimate:
- 2 houses per development point, up to 60;
- city centre tier 1 below 10 development, tier 2 below 20 and tier 3 from 20;
- house tier 1 + development / 10, up to 4;
- one development building for the largest component when it reaches 5, at level component / 5, up to 4.

Houses scatter uniformly by area between 0.4 texels and 0.7 + 0.26 × √houses texels from the city position. They are kept inside the province, with a random yaw, from a per-province seed. They are `sprawl` sites: models only, with no marker. `MERCATOR_COAST_MODELS=1` keeps models on in the coast study for city comparisons.

Open:
- the tier rules (era, technology or development);
- EU4's real house count and layout, which looks directional rather than a disc;
- which component or components produce development buildings;
- per-component building levels;
- the shrink and draw distances (`CITY_SPRAWL_SHRINK_DISTANCE` 150, `CITY_SPRAWL_DRAW_DISTANCE` 200);
- updates when development changes during play.

## Province flags (2026-11-27)

EU4 stands its `flag` map item at every owned province's city. The item is `gfx/models/Mapitems/flag.mesh`, scale 0.35, skinned to five bones and driven by `flag_idle.anim`. Its material uses `PdxMeshTextureAtlas`: the second UV set samples the owner's flag from an atlas, and the colour is `lerp(diffuse, flag × diffuse, diffuse.a)`.

Mercator adds a `flag` site at each owned city, carrying the owner's catalog id. At load, every owning country's flag (`gfx/flags` TGA) is box-filtered into a 64-pixel cell of one atlas, with each cell's UVs inset half a texel. The mesh shader applies the same blend.

The flag waves through `flag_idle`. At load the skinned mesh is posed on the CPU at up to 48 evenly sampled frames, and each flag plays them from its own phase. The mesh reader keeps skin indices and weights; the skin arrays hold four slots per vertex even when the `bones` field says fewer (the flag declares 3). `MERCATOR_COAST_TIME_MS` sets the clock for the coast-study frames.

Flags are drawn a quarter larger than the binding's 0.35. You judged them short against EU4; EU4's own on-map scale has not been measured at more than one zoom. Flags and crowns are drawn in a second model pass after the province and country names, so they stand over the names as in EU4.

**Shadow.** In the live Aragon view each flag cast a soft shadow of its cloth. The shadow lay north-north-west: about 0.37 × the cloth's height to the west and 0.82 × to the north, allowing for the camera's foreshortening. Its core fell to 0.25–0.3 of the land's luma, matching the 0.7 shadow weight in `border.shader`. Mercator projects the cloth along that measured offset onto the ground under the flag, without depth testing so that relief cannot hide it. The thin pole is left out, as EU4's soft shadow loses it. Four samples offset half a model unit, each 0.26 opaque, soften the edge. The direction is measured, not derived from EU4's shadow camera.

**Crown.** Each capital's flag carries the `capital_indicator` crown (`gfx/models/Mapitems/capital_indicator.mesh`, scale 1.5), lifted to the top of the pole (18.57 flag units).

Open:
- EU4's real shadow filter and direction at other camera angles;
- occupation (EU4 may fly the controller's flag);
- the flag's on-map scale at other zooms.

## Ground decorations

The adapter reads the `ambient_object` filename declared in `map/default.map`. It indexes named `.asset` entries from `gfx/entities` and `.gfx` mesh bindings from `interface/assets` in resolved layer order. The last visible named definition wins, and short clone chains are followed. A stock placement file is suppressed if the province raster comes from a different layer. An independently supplied placement file can decorate the underlying map.

A group’s `type` selects the entity. The stock pyramids and desert skeleton objects reuse an unrelated per-instance name, so resolving by that name produced the wrong model. Each placement uses east, up, north and converts north to top-origin map coordinates. The authored vertical value is treated as an offset from the sampled ground. The input yaw is in degrees, and the group scale multiplies the binding scale. Exact duplicate transforms are coalesced. The close map layer uses frustum and viewport culling and shares the draw batch with buildings and trees. It is skipped in diagnostic map modes.

The current subset covers stationary, initially visible ground placements with zero pitch and roll. Wildlife and windmill animation, waterborne decorations, map frames, scenario-triggered visibility and DLC archive discovery or authorization remain open. The installed rig diagnostics still validate geometry, CPU animation sampling and attachment transforms independently of this static GPU path.

## Verification

The synthetic GPU suite exercises quoted Windows paths, ground coordinates, degree rotation, and exclusion of animated, hidden and malformed entries. The installed GPU suite checks the Pyramids of Giza in Cairo and a desert skeleton in Kalahari, verifying source transforms, mesh upload, framebuffer contribution and the original province IDs. The native 1444 lobby provided a qualitative reference for Cairo and Alexandria city centers, flanking forts and port orientation. A legacy-test error dialog covered part of the native view, and exact landmark placement and scale comparisons remain open.

Set `MERCATOR_GROUND_CAPTURE=1` with `--eu4-map-parity` to render the same camera with the ground layer enabled and disabled in Cairo and Kalahari. It writes `ground-objects.tsv` with batch and GPU timing. With `--eu4-map-mod` and a capture path, the same option checks a mod-supplied landmark and captures its framebuffer contribution. [Visual regression tests](VISUAL_REGRESSION_TESTS.md).
