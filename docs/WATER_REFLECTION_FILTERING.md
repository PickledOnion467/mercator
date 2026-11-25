# Close-water reflection filtering

The study uses the registered 3440×1440 Kerch camera, the paused 11 November 1444 vanilla scenario and six fixed phases spaced 234 ms apart. It holds the map, wave constants, normal texture, lighting and surface composition fixed within each filtering comparison. Ordinary and experimental refraction plus scene restore paths were captured separately. Each sample is a UI-free open-water crop. Its fine-detail RMS is the luma residual from four neighboring pixels two pixels away.

The installed `reflection.dds` cubemap supplies the original mip chain. Mercator's automatic sampler selected median levels of about 5.98 in the central crop, 5.54 in the west and 5.66 in the east. The red channel of `reflection-lod-*.bmp` encodes the driver-reported mip selection, with `mip = 16*R/255−4`. The green channel encodes the unclamped level with the same scale. The blue channel marks directions that select the +Y face. The central and western crops predominantly sampled other faces, while about 84% of the eastern crop sampled +Y. The LOD readback uses a GLSL 4.00 diagnostic variant in the preview's existing OpenGL 4.3 context.

| Ordinary water | Central RMS | West RMS | East RMS |
| --- | ---: | ---: | ---: |
| Native EU4 | 5.645 | 5.195 | 5.867 |
| Automatic Mercator filtering | 2.404 | 4.041 | 1.679 |
| Reflection cubemap omitted | 0.403 | 0.381 | 0.395 |
| Base level of the installed cubemap | 4.811 | 6.106 | 2.468 |
| Reflection mip bias of −1 | 2.757 | 4.015 | 1.666 |
| 4× anisotropy on the cubemap | 2.441 | 4.086 | 1.704 |
| 4× anisotropy on the wave texture | 2.405 | 4.019 | 1.678 |
| Source Fresnel | 2.555 | 4.325 | 1.772 |
| Source Fresnel and lighting | 2.571 | 4.476 | 1.975 |

Automatic mip selection suppresses substantial close-up detail in the supplied cubemap. Forcing level zero roughly doubles central fine detail and brings temporal luma change from 3.21 to 4.97 per frame, compared with 8.06 in native EU4. It increases the western patch's mean luma from 91.3 to 96.1, compared with 67.1 in the native footage. The eastern patch retains a larger contrast gap. Individual east or north direction mirrors improve some crops and weaken others. The installed user's EU4 settings specify `maxanisotropy=4`, but that value produced negligible gains in either Mercator sampler. Which mip levels or sampler state the original runtime actually used remains unverified.

## Live experiment

`MERCATOR_WATER_REFLECTION_MAX_LOD=0` enables base-level reflected detail at close zoom. Values from 0 through 10 are accepted. The setting uses the original texture levels and the existing trilinear sampler. It starts with the full available chain through zoom 8 and blends to the requested limit by zoom 26. The unconfigured preview uses ordinary automatic filtering. The effect changes the reflected component. The normal field, clock rate, coast opacity and refraction source use their existing inputs.

The live setting at zero reproduced the diagnostic level-zero output pixel for pixel within all three measured crops across six phases. A setting of 2 raised fine detail to 4.38, 5.62 and 2.36 RMS in the central, western and eastern crops. The central sequence retained more visible motion, while the eastern patch's frame-to-frame luma change dropped from 2.46 to 1.84. The result supports a close-view option and leaves brightness, reflected-face orientation and eastern fine detail open.

To repeat the comparison, set `MERCATOR_WATER_REFLECTION_STUDY=1`, `MERCATOR_SURFACE_PROBES=1`, `MERCATOR_WAVE_REFERENCE_CAMERA` to `tools/eu4_kerch_camera.tsv`, and `MERCATOR_PARITY_SIZE=3440x1440` for the `--eu4-map-parity ASSETS EU4_ROOT OUTPUT` capture. The output contains the rendered variants, reflection data and driver LOD buffers. Anisotropy variants are captured on compatible drivers. [Kerch camera and motion calibration](KERCH_WATER_CALIBRATION.md).

Median synchronized GPU draw time on Radeon RX 9070 GRE was 0.474 ms for ordinary automatic filtering and 0.466 ms when the diagnostic sampled level zero. The experimental refraction and scene restore path measured 1.015 and 1.011 ms. These are six-phase GPU draw medians from a local capture session.

The Release build passed all eight vanilla GPU tests and five data tests. The paused runtime captured 15 animated frames at each of five cameras. Its sampler readback reported LOD limits of 10 at zooms 6 and 8, about 8.74 at zoom 12, about 1.26 at zoom 22, and 0 at zoom 45 with the base-level option enabled. The 28 views at zoom 8 or lower produced identical framebuffers with the limit enabled. All 38 default reference framebuffers matched the preceding checkpoint.

The follow-up D3D9 and OpenGL replay verified the cube face order and identified a smaller seam-filter mismatch in the vanilla preview. [Cross-API cubemap sampling](WATER_CUBEMAP_API.md).
