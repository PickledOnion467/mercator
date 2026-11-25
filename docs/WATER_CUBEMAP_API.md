# Vanilla water cubemap sampling across graphics APIs

The local EU4 system log identifies Direct3D 9. The installed water effect declares a cube sample with linear minification, magnification and mip filtering. The local options file specifies 4× anisotropy, but the effective runtime cubemap state is unavailable. A read-only search of 122 installed DLC ZIP directories found no replacement for the stock cubemap, wave DDS, cloud bitmap or water shader under those file names.

## Controlled comparison

The standalone probe loads the same locally installed `map/terrain/reflection.dds` BC1 blocks and authored mip levels into both APIs. It submits identical floating-point reflected rays to an independent D3D9 pixel shader and OpenGL fragment shader on the same machine. Eight fixtures cover isolated faces, a continuous face-edge crossing, and two phases in each of three registered Kerch crops. The Kerch rays use the local `noise-2d.dds` and the source-driven wave directions and rates. Each 128×128 render is read back as RGB. The report discards the outer two pixels and separates directions near a face boundary, where the second-largest absolute ray component is at least 95% of the largest.

Explicit level-zero filtering of the six interior faces matched every measured RGB value on the Radeon RX 9070 GRE. With face-local OpenGL filtering, the six Kerch level-zero samples stayed within one RGB code value of D3D9 at every measured pixel. This supports the current DDS face order, compressed upload and face orientation. Automatic trilinear filtering had some pixel differences between APIs. Mean luma and fine-detail RMS were close enough that the API change alone cannot explain the bulk contrast and brightness gaps in the matched preview.

| Kerch fixture | RGB error with seamless OpenGL edges | RGB error with face-local edges | Near-edge error, seamless / face-local |
| --- | ---: | ---: | ---: |
| Central | 2.294 | 1.252 | 5.036 / 1.267 |
| West | 2.076 | 1.966 | 4.562 / 1.756 |
| East | 1.603 | 0.808 | 5.548 / 0.881 |

The errors are mean absolute differences per 8-bit RGB component against the D3D9 readback, averaged over two phases. Selecting 4× anisotropy for this D3D9 cubemap did not change its measured output on the local driver. The same OpenGL option with face-local filtering produced substantially larger errors. This captures a sampler compatibility result under controlled inputs. The original game's texture binding, effective runtime mip restriction, scene render targets and fog values still need independent evidence.

## Preview implementation

Vanilla Mercator uses face-local OpenGL cubemap filtering, which is closer to the measured trilinear D3D9 behavior. The reflection study includes `reflection-seamless` as a control. The live water test checks the cube-edge state when it checks the active cubemap and wave clock. The sampler continues to use the authored texture chain and the existing optional close-zoom mip limit. This change targets face boundaries and leaves the eastern contrast and western brightness discrepancies visible.

The seamless control reproduced all six earlier 3440×1440 images byte for byte. With face-local filtering, central fine-detail RMS rose from 2.40 to 2.50 and eastern fine-detail RMS rose from 1.68 to 1.81. Central mean luma moved from 78.88 to 78.95. A full set of 38 ordinary 1920×1080 captures rendered successfully. The intended sampler change altered a median of 4.46% of RGB components across those frames. The measured median GPU time was 0.508 ms in both registered filtering modes. All 13 targeted Release tests passed, including the live paused water test. The independent installed-shader readbacks also passed.

## Reproduce

Build the existing standalone diagnostic and point it at the local texture and camera data. Run from the Mercator repository and choose a writable scratch folder for the probe, ray data and measurement output.

```powershell
$game = 'D:\SteamLibrary\steamapps\common\Europa Universalis IV'
$scratch = Join-Path $PWD 'work\cube-probe'
New-Item -ItemType Directory -Force $scratch | Out-Null
$probe = Join-Path $scratch 'probe.exe'
g++ -std=c++20 -O2 -static-libgcc -static-libstdc++ .\tools\eu4_glsl_probe_win.cpp -o $probe -lopengl32 -lgdi32 -luser32
python -B .\tools\eu4_cube_rays.py $game .\tools\eu4_kerch_camera.tsv "$scratch\kerch.rays"
& $probe cube-api "$game\map\terrain\reflection.dds" "$scratch\kerch.rays"
```

The optional D3D9 sampler uses Windows system DLLs. The probe creates its own hidden device and reads the local assets. The renderer retains no dependency on D3D9. [Reflection mip study](WATER_REFLECTION_FILTERING.md).
