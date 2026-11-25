# Draft integration contract

The SDK at checkpoint cfcdf6b exposes Scenario, Map, Geography and dated country/province snapshots in public headers. Import through a narrow adapter after the engine baseline is accepted. The SDK supplies original province IDs, country tags and an SDK-local country ordinal. Allocate Mercator IDs in deterministic order and keep explicit old-to-new vectors. Index zero remains reserved in the raster. Validate original IDs and compact capacity before filling generated containers.

Inputs are width, height, a contiguous top-left row-major province raster, province bounds/centroids, country colors and ownership, regional tables, indexed terrain/rivers and original adjacency. Hold source data for the duration of initialization. Translate the province raster once directly into engine-owned storage. Convert X/Y game positions to the renderer coordinate convention in the importer and verify samples. Candidate traversal is advisory.

Validate dimensions and multiplication overflow, orphan colors/IDs, owner ranges, graph offsets and edge destinations, date range and supported layout version before mutating state. Then create countries/provinces, apply metadata and political ownership, install raster and geometry, register calendar/hooks and build renderer resources. Keep versioned save/checksum contracts explicit. No SDK edits or engine link were made.
