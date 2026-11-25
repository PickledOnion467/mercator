# Performance benchmarks

The optional Catch benchmark in tests/module_tests.cpp includes a 16,000-province synthetic day advance and save checksum. Run tests_project.exe "[.benchmark]" from an isolated workspace and record build type, sample count, mean and variance. This workload excludes the Victoria II simulation and renderer. Measure map import, memory, rendering, save/load and synchronization independently when those paths are available.

Recovered Windows x64 Release build, 20 samples:

- A synthetic day advance averaged 12.95 ns, with a 0.44 ns standard deviation.
- The save checksum averaged 908 µs, with a 45 µs standard deviation.
