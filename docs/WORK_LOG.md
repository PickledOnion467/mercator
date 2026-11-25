# Recovery work log

- Located and authenticated the original Claude checkout and separate backup manifest.
- Saved the pre-edit branch history, dirty source files and generated-header snapshot.
- Compiled the main game, launcher and debugger from the recovered CMake tree and repaired the save editor's targets.
- Reproduced legacy crashes against the backup, diagnosed a synthetic save migration mismatch and tested isolated direct launcher dispatch.
- Inspected the independent SDK public interfaces in read-only mode and drafted the import contract.

## 1444 map rendering pass

- Established a 36-image reproducible before/after suite in `cdafed9`. The two shared image links were unavailable, so the reference audit used the live vanilla lobby and local menu captures.
- Added a displaced heightmap, picking against the displaced mesh, macro normal lighting and installed terrain atlases in `d5a1da3`.
- Added shallow-water shading, noise-driven waves, vector river strokes, twelve static data modes and relief-aware cursor zoom in `3d4067f`.
- Loaded static PDX tangent and secondary-UV channels with optional normal/specular textures and installed tree tint in `66ed1c2`.
- Loaded the installed bitmap font with kerning in `d3c4449`. Refined river bends and used actual ownership to fit country labels in `623e5b8`. Added a synthetic visibility fixture, optimized map-copy culling and picking in `3515cf7`, then validated scenery culling and recorded timings and draw calls.
- Verified the pinned SDK against the installed Anbennar directory. Routed map graphics, fonts and flags through the same ordered file resolver and exercised the resulting engine preview in political and terrain modes.
- Retained both preview tags and the `cfcdf6b` SDK pin. See [the comparison matrix](MAP_PARITY.md) for observed differences and [the test instructions](VISUAL_REGRESSION_TESTS.md) for the repeatable suite.

## Asset audit and live water

- Inventoried 25,400 installed graphical resources including Anbennar and 122 DLC archives. Added a compressed DDS cubemap fixture and recorded the original stationary water in `0c44d27`.
- Observed stock Mediterranean and Atlantic shallows and muted open water in the live 1444 lobby. The Mercator baseline responds to its clock but rarely changes by more than one encoded RGB level.
- Wired the stock cubemap, two-layer RGB water normals and height-based original color fields into the preview. The contrast remained too faint until the texture's authored mip levels were preserved. Verified the live clock, submitted texture handles and water-only framebuffer changes at three ocean regions and one inland lake across five camera views. See [water validation](WATER_ANIMATION_VALIDATION.md).

## Installed terrain materials

- Read the resolved terrain roles and used the installed diffuse alpha, RGB normals and authored atlas mips in the terrain shader. Validated fixed-camera terrain captures in vanilla and a close-up using Anbennar's material 13.
- Added an isolated GPU terrain fixture and verified the original province picking regressions. Added offscreen capture sizing for repeatable higher-resolution benchmarks. [Terrain details](TERRAIN_RENDERING.md), [capture instructions](VISUAL_REGRESSION_TESTS.md).

## Political material and 1444 occupations

- Composed installed diffuse-atlas luminance and historical RGB under geographic normal lighting. Used the SDK's original land classifications to retain the full terrain material in unowned or impassable land.
- Confirmed three dated REB controller records in the installed scenario. Added the original occupation alpha mask and a Marwar framebuffer comparison, while retaining the raw country palette and original province ID crosswalk. [Political material and comparison](POLITICAL_MAP_RENDERING.md).

## Curved borders and international ribbons

- Shared a curved contour between close fill and line coverage, with the existing tiled draws at distance. Added separate lake outlines and selected province and country borders in both paths.
- Inspected the live northern Italy lobby at close range and the installed two-sided border textures. Verified the paired texture contribution in the Mercator framebuffer. [Borders and coastlines](BORDER_RENDERING.md).

## Perspective camera

- Measured the close Lombardy lobby and used the observed camera scale and direction with the installed height definitions. Projected the map, rivers and installed static meshes through a common viewpoint.
- Added frontmost terrain-ray picking, cursor-anchored zoom and drag, and repeated the fullscreen and wrap checks in perspective. [Camera and projection](CAMERA_AND_PROJECTION.md).

## Territory-aware country labels

- Inspected the live 1444 lobby at distant political zoom and the installed Trajan Pro bitmap font. The old straight baseline used five ownership probes and could skip them for the selected country.
- Derived paths across connected owned land, trimmed transparent atlas padding and checked projected glyph bounds against picking. The stationary camera reuses the layout and GPU buffer. [Country label rendering](COUNTRY_LABEL_RENDERING.md).

## Shared map lighting and materials

- Inspected the live 1444 political lobby around the Venetian coast and checked the installed map, water, terrain, tree, river and object lighting inputs.
- Replaced hardcoded light vectors and the fixed red-channel mesh highlight with resolved diffuse profiles, packed alpha reflectivity and a camera-dependent specular term. Documented the framebuffer transfer and tested both conversion states on the GPU. [Lighting and materials](LIGHTING_AND_MATERIALS.md).

## Forest placement and authored detail levels

- Checked the indexed placement bitmap, original tree meshes and live native Siberian canopy. Added a wrapped tile index and selected authored mesh levels by their projected size.
- Added terrain-aligned clusters, a geographic color overlay and the foliage season table. Isolated mesh texture slots after the live-water regression identified a binding conflict. [Vegetation rendering](VEGETATION_RENDERING.md).

## Seasonal terrain, light and snow

- Compared the native November 1444 and January 1492 lobby palettes and inspected the installed colormaps, date windows, regional light and winter severity lists.
- Added deterministic colormap transitions, seasonal surface lighting with regional profiles, and climate-driven terrain and canopy snow. Added synthetic and local framebuffer checks and fixed-date capture presets. [Seasonal rendering](SEASONAL_RENDERING.md).

## Authored ground objects

- Inspected Cairo and Alexandria in the native lobby and traced positions through ambient type, entity, mesh and texture declarations. Corrected the backslash path interpretation and moved fort height sampling to the displayed anchor.
- Added depth-tested stationary ground objects in the existing mesh batch and resolved mesh materials through the same directory layers. [Map object compatibility](MODEL_COMPATIBILITY.md).

## Static map modes and authored colors

- Added component development, terrain categories and separate climate, winter and monsoon modes. Exposed assigned water members in geography and trade diagnostics.
- Resolved original palettes and verified representative colors and original IDs in the Release framebuffer. Compared the native 1444 religion and trade views and produced repeatable captures for all modes. [Static map modes](MAP_MODE_SUPPORT.md).

## Fog of war and terra incognita

- Inspected the local shader inputs and shared fog texture. Added render-thread visibility snapshots, immediate observer changes, and interruptible discovery transitions.
- Matched the visibility pass to the frontmost relief, hid fully concealed province selection and added installed and synthetic framebuffer checks. [Visibility rendering](VISIBILITY_RENDERING.md).

## Layered graphics and alternate map dimensions

- Used import tracing and an independent raster count to locate the alternate-size crash at the 28,000-entry generated adjacency table. Retained the full SDK graph and verified Elder Scrolls Universalis with 30,065 pairs.
- Shared the layer-ordered entity and mesh resolver, followed the bitmap font's declared page, and added graphical probes for terrain, water, labels and site meshes. Tested both installed total conversions and added a procedural two-layer CTest regression. [Graphical mod compatibility](GRAPHICAL_MOD_COMPATIBILITY.md).

## Landmark-fitted native references

- Added an optional capture path that fits Mercator's existing camera projections to native screenshot landmarks and reports the residual for each point.
- Compared actual Caribbean and East Asian political views at 3440×1440 and recorded a closer native Mediterranean menu terrain view. The comparison exposes coastal lighting, outline and typography differences independently of the observed low-zoom framing. [Native reference comparisons](NATIVE_REFERENCE_COMPARISONS.md).

## Map surface probes

- Added 18 optional GPU views for raw raster values, terrain and water normals, water depth, coast classes, authored color and light terms. Recorded the live texture bindings and compared CPU and GPU province coordinates at two cameras.
- Quantified the reduced coastal contrast in the fitted Caribbean view with samples from the native lobby, the installed water colormap and the composed scene. [Surface diagnostics](SURFACE_DIAGNOSTICS.md).

## Experimental water refraction

- Added a cached half-resolution seabed pass and sampled it with the installed water normals in screen space. Verified framebuffer changes, camera invalidation, picking and the fallback.
- Compared the fitted Caribbean and East Asia views. The new path improved outer-band brightness and reduced nearshore brightness, so it remains opt-in. [Experimental water refraction](WATER_REFRACTION.md).

## Fitted vanilla water optics

- Isolated the cubemap, geographic tint, projected eye, Fresnel, fog and specular in fixed vanilla comparisons. Adopted the installed specular equation in the experimental depth-lit path and verified paused motion and the ordinary renderer. [Fitted water optics](WATER_OPTICS_STUDY.md).
