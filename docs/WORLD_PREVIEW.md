# World preview

On Windows, run the recovered Release executable with an absolute engine source or asset root:

    Mercator.exe --synthetic-map ENGINE_ASSET_ROOT [CAPTURE.bmp]

Without a capture argument the window is interactive. Use left click to select a province, middle drag or arrows to pan, wheel to zoom, and Home to fit. In synthetic mode Space advances the module date. S and L round-trip the existing save section in memory.

The capture argument runs a hidden WGL test. It reads samples from the actual framebuffer and checks selection against the CPU raster, including after pan and zoom. It also checks that loading restores the date and save checksum, then records an OpenGL benchmark in a sidecar .txt file. Synthetic mode uses an odd-width 129 by 61 raster so the RG8 upload tests unpack alignment.

This opt-in path reuses Alice's WGL wrapper, tessellated land mesh, map vertex shader, packed province texture and flat-camera transform. A small political fragment stage replaces the normal game texture dependencies in preview mode. The ordinary game startup and existing graphics pipeline remain separate.

The Windows Release smoke passed on OpenGL 4.6, AMD Radeon RX 9070 GRE. The first run initialized in 192 ms, averaged 0.167 ms per synchronized draw, and peaked at 192 MB process working set. This is an isolated map workload.

Use an isolated TEMP and MERCATOR_DATA_DIR. No launcher, scenario files, audio, multiplayer or Victoria II simulation run in preview mode.
