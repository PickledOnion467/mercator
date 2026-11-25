# Performance benchmarks

The optional Catch benchmark in tests/module_tests.cpp includes a 16,000-province synthetic day advance and save checksum. Run tests_project.exe "[.benchmark]" from an isolated workspace and record build type, sample count, mean and variance. This workload excludes the Victoria II simulation and renderer. Measure map import, memory, rendering, save/load and synchronization independently when those paths are available.

Recovered Windows x64 Release build, 20 samples:

- A synthetic day advance averaged 12.95 ns, with a 0.44 ns standard deviation.
- The save checksum averaged 908 µs, with a 45 µs standard deviation.

## EU4 preview

Two isolated Windows x64 Release runs loaded 5632 by 2048 pixels, 3,925 raster-backed provinces and 974 nations. Import took 1,489–1,537 ms and full context, mesh and texture readiness took 1,630–1,674 ms. Peak process working set was approximately 219 MB. Sixty 1100 by 590 map draws with glFinish averaged 0.156–0.161 ms per draw on an AMD Radeon RX 9070 GRE with OpenGL 4.6. The test excludes presentation, interaction compositing and gameplay simulation.

Both runs exited cleanly with byte-identical BMP captures. At fit zoom, 22,909 of 22,914 homogeneous reference samples matched the SDK political PNG exactly in RGB. All 7,258 non-water samples matched, covering 401 distinct colors. The sampling excludes original border pixels.
