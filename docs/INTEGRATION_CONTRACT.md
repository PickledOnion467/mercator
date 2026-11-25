# Draft integration contract

The SDK at checkpoint cfcdf6b exposes Scenario, Map, Geography and dated country/province snapshots in public headers. Import through a narrow adapter after the engine baseline is accepted. The SDK supplies original province IDs, country tags and an SDK-local country ordinal. Allocate Mercator IDs in deterministic order and keep explicit old-to-new vectors. Index zero remains reserved in the raster. Validate original IDs and compact capacity before filling generated containers.

Inputs are width, height, a contiguous top-left row-major province raster, province bounds/centroids, country colors and ownership, regional tables, indexed terrain/rivers and original adjacency. Hold source data for the duration of initialization. Translate the province raster once directly into engine-owned storage. Convert X/Y game positions to the renderer coordinate convention in the importer and verify samples. Candidate traversal is advisory.

Validate dimensions and multiplication overflow, orphan colors/IDs, owner ranges, graph offsets and edge destinations, date range and supported layout version. Create countries/provinces, apply metadata and political ownership, install raster and geometry, register calendar/hooks and build renderer resources. Keep versioned save/checksum contracts explicit.

## Implemented preview adapter

The optional Windows target links the clean, independently buildable SDK pin cfcdf6b97646281e1ef9b719b9faccc657c8a4c5. The adapter creates generated Alice nations and assigns colors, province owners, positions, capitals and geometric adjacency. It allocates raster-backed land provinces before lakes and seas to preserve Alice's water-ID threshold. Empty SDK slots keep mapping value zero. Original IDs and country tags remain available through the SDK sidecar and bidirectional province crosswalk. The 16-bit raster moves into the renderer and is remapped in place without a second full copy.

The preview retains terrain and river bytes, geographical positions, regional tables, province history and candidate traversal in the owning snapshot. It does not assign Victoria II terrain modifiers to the imported provinces, use candidate traversal as legal movement or run Victoria II simulation ticks. Height-minus-Y maps the SDK position convention to image selection, and the Alice centroid field uses the corresponding bottom-origin convention. Gameplay saves and multiplayer remain outside the EU4 preview. No source changes were made to the SDK.
