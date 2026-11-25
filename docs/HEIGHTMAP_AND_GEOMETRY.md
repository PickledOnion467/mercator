# Heightmap and geometry

Mercator reads the filename declared in the resolved map configuration. The grayscale BMP is validated against the province raster dimensions and normalized to top-down rows. Sampling uses the existing 200×200 preview grid and a shoreline reference to keep coastal land near the water level. The relief scale is 0.28 in the preview's map coordinates. Projected vertical slopes are bounded so that the screen-to-map inverse uses a unique row and triangle. Strokes and site anchors use the same height field as the land surface.

The installed source normal bitmap stores east, north and up. In sampled vanilla data, the red channel correlated at -0.856 with the eastward height gradient. Green correlated at +0.905 with height increasing down the top-down raster. In Anbennar the corresponding correlations were -0.961 and +0.968. The comparison used every fifth macro-normal texel, approximately mapped to the corresponding heightmap coordinates, with symmetric height differences around each sample. It checks axis convention in raster coordinates.

The installed GPU suite covers a visible Alpine point with an authoritative province ID, the projected triangle inverse, panning, zooming and horizontal wrapping. The source game uses its own camera height scale and vertex level of detail. Native vertex spacing, displacement magnitude and matched perspective remain open.
