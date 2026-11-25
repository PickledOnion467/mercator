# EU4 shader compatibility audit

Verified against the read-only Steam installation of EU4 1.37.5.0 Inca, checksum 491d. The declaration reader traversed all 35 shader and 10 include files in `gfx/FX`. It identified 143 effects and 111 stage sampler declarations and resolved all explicit includes and effect entry points. The detailed inspection covers desktop water, lakes, terrain, underwater terrain, shared lighting, visibility, shadows and scene restore. The remaining effects were inventoried at the declaration level.

```powershell
python .\tools\audit_eu4_shaders.py "D:\SteamLibrary\steamapps\common\Europa Universalis IV" > shader-inventory.json
python .\tests\test_eu4_shader_audit.py
```

The reader emits declarations, source line numbers for effects and buffers, include closure, shader variant symbols and sampler states. Shader bodies stay in the installation. Runtime assignments made by the EU4 engine require separate evidence.

## Texture inputs and states

`pdxwater.shader` and `pdxmap.shader` directly include `constants.fxh`, `standardfuncsgfx.fxh`, `pdxmap.fxh` and `shadow.fxh`. The sampler indices and states below are literal effect metadata. The files in the last column are candidates identified by map configuration, asset shape and content, naming, or verified Mercator bindings. Native file-to-slot assignments made by the engine remain unverified.

| Stage | Slot and declared meaning | Local candidates or host data |
| --- | --- | --- |
| Water pixel | 0, height | `map/default.map` selects `map/heightmap.bmp`. The ocean uses normalized height codes. |
| Water pixel | 1, static normal | `map/terrain/waternormal.bmp`, constant RGB (129,129,255) across 512×512 pixels. The two lit entry points use the moving normal resource in slot 4. |
| Water pixel | 2, reflection cube | `map/terrain/reflection.dds`, 1024² BC1, 11 levels. It carries the surface detail restored by the cubemap correction. |
| Water pixel | 3, geographic water color | `map/terrain/colormap_water.dds`, 2816×1024 BC1, 12 levels. |
| Water pixel | 4, animated noise | `map/terrain/noise-2d.dds`, 256² uncompressed BGRA storage, one authored level and opaque alpha. The shader sees logical RGB order. |
| Water pixel | 5, refraction | Screen-space color target supplied by the host. The terrain file declares an underwater effect consistent with this role. The scheduler and target format need runtime evidence. |
| Water pixel | 6–7, ice color and normal | `ice.dds` and `ice_normal.dds` in `map/terrain`. |
| Water pixel | 8–9, visibility field and detail | Scenario-dependent field and installed `Fogofwar.dds` candidate. |
| Water pixel | 10–11, shadow and terra incognita color | Screen-space shadow and mapped TI data from the host. |
| Water pixel | 12–13, province color and indirection | Generated lookup textures with dimensions from the map buffer. |
| Terrain vertex | 0, height | Height field for the vertex texture variant. Alternate vertex records carry heights and LOD edge snap selectors. |
| Terrain pixel | 0–5, diffuse atlas, height normal, two seasonal tint inputs, normal atlas, terrain IDs | Candidates `atlas0.dds`, `map/world_normal.bmp`, paired seasonal colormaps, `atlas_normal0.dds` and a derived four-channel lookup from terrain codes. |
| Terrain pixel | 7–13, province indirection, FoW, FoW detail, occupation, province color, shadow, TI | Generated textures and tiled detail, including candidate `occupation.dds`, `occupation_terrain.dds` and `Fogofwar.dds`. |
| Terrain pixel | 14–15, monsoon field and mud diffuse | Host seasonal field and the installed `mud.dds` candidate. |

Water noise wraps in both directions with linear minification, magnification and mip selection. The candidate noise map has one authored level, which Mercator samples without generating extra levels. Reflection declares mirror addressing and linear mip filtering. Refraction clamps. The water province lookups declare point magnification with linear minification and mip selection. The terrain IDs and province lookups use point filtering. OpenGL units require a stage-aware remap because the two native stages reuse slot numbers.

## Water and lake equations

- The ocean uses a plane at world height 19. The separate lake vertex stage uses geometry elevation. Both apply a half-texel offset, normalize map coordinates, reverse geographic V and use map padding factors. A GL host with unpadded textures can use logical UV after verifying the half-texel offset and wrap seam. The shader source leaves the native padding and time uniform assignments to the host.
- Two RGB noise samples repeat 300 and 390 times per shader UV unit. Each subtracts the channel center, then the summed vector gets a 1.5 up bias and is normalized in east/up/north order. The literal time factors yield phase velocities of (0.018, 0.042) and (−0.036, −0.009) repeats per **engine clock unit**. Native seconds per unit are unresolved. Mercator advances the same texture inputs with its steady-clock seconds and independent velocity constants. The native cube rotation varying is unused by the audited lit paths.
- The ocean coverage ramp uses height codes near 93.7. The lake compares its own surface elevation to a differently scaled terrain sample. Before ice is applied, the sea can blend the water color with the second province palette bank by its alpha. The lake starts from geographic water color.
- Desktop reflection preserves the reflected ray's vertical component. The sign inversion is specific to the OpenGL ES branch. Desktop refraction projects into screen space, adds the supplied half-pixel offset and displaces the sample by the wave normal and clip-depth scale. The ice-free refraction sample blends 30% geographic water color. The reflected weight at incidence cosine c is 0.25 + 0.75 × (1 − 0.5c)^10, with c clamped to [0,1]. Ice attenuates reflection. The sea and lake use the same water highlight with exponent 0.9 times the map width and gain 3.
- The lit output applies snow, wave-displaced screen shadow, view-angle fog and visibility, adds saturating specular, then blends TI. The effect uses source-alpha RGB blending over the scene. Its water response has no separate half-Lambert multiplier. Mercator's verified checkpoint still uses its own diffuse and Fresnel terms, shoreline treatment and optional refraction target. Substituting the source-derived highlight in the Black Sea study barely changed either measured patch.

## Terrain and final composition

- The area around each pixel is encoded in a generated texture of four material IDs with a homogeneous-neighborhood sentinel. The atlas has 4×4 tiles of 512 texels each. The source repeats the tiles at frequency 128 with map aspect correction, selects an integer mip in [0,6] via derivatives, and insets sampling at the level's texel centers. When the multisample condition permits, mixed neighbors are blended using diffuse atlas alpha. Terrain combines height and detail normals in a tangent frame, blends two seasonal geographic textures and applies snow, monsoon and occupation effects.
- The combined terrain/ownership effect switches lighting paths at palette alpha 0.82. The political path uses a geographic overlay of 0.5 and mixes 0.4 times terrain luma with 0.45 times province color before map lighting and occupation stripes. The shared light response is squared half-Lambert, with white diffuse, intensity 1.5 and ambient 0 for terrain. Objects use intensity 1.2 and ambient 0.2. `common/defines.lua` supplies incoming light (−1, −1, 0.5) and a different shadow vector (−5, −8, 5).
- The underwater pass uses a height clip around world water height 19, one tile repeat per 32 map units, a blend from the detail tile into geographic color over world height 17–18.5 and a cubic height factor on the normal before lighting. Mercator's half-resolution experiment uses its own height-to-tint mapping. Upcoming measurements should isolate that height and coverage contract together with scene restore before tuning shoreline color.
- The common shader samples two province color banks through RG indirection, resolves four neighboring IDs and interpolates the resulting colors. The native visibility texture carries TI in R, season interpolation sources in G/B and visibility opacity in A. Shared fog uses squared distance thresholds corresponding to 80 and 150 map units, a cap of 0.7, a blue-gray fog color and a view-angle term. The unlit shadow routine performs five depth comparisons. The lit routines consume the resolved screen shadow. `shadowblur.shader` declares horizontal and vertical filters. The shadow geometry, encoding, target sizes and pass order remain host responsibilities.
- `restorescene.shader` uses separate latitude-band HSV and RGB seasonal controls, then remaps levels from 0.04–0.8. Its bloom variant adds a filtered bright term before the restore transform. `posteffect_base.fxh` provides the season and blur layout. Related downsample and bloom effects also exist, and the installed settings request bloom. Which targets were active in a screenshot needs runtime evidence. Mercator currently applies seasonal effects during material draws, so material values should be distinguished from native post-processed pixels.
- `river.shader` independently samples and animates two surface normals along river geometry, distorts the bed lookup and adds specular. The audited sea and lake effect has no foam or water-border sampler. The two noise layers acting through the detailed cube explain the observed ocean texture in Mercator. Other engine use of the installed foam or border tiles remains unresolved.

## Runtime compatibility

A versioned effect loader paired with independently implemented GLSL is feasible. Mercator already has a VFS, DDS loader, OpenGL programs and framebuffer targets, wrapped geometry, qualified native asset lookup and picking. It already reads selected installed lighting constants and Lua graphics defines. The effect metadata and supported variants can be resolved once at load time.

| Layer | Compatibility work |
| --- | --- |
| Effect declarations | Parse named stages and code blocks, struct semantics, include order, buffer declarations and draw state. Validate against the active resource resolver. The diagnostic reader implements the declaration subset used in this audit. |
| Shader assembly | The installation ships GLSL and HLSL compatibility headers. The GLSL header already maps types, texture functions, derivatives, coordinate conventions and scalar operations. A controlled GLSL bridge must also assemble stage interfaces, map semantic inputs and outputs, and supply stage and variant flags. Check matrix order, clip-space depth, pixel-center conventions and projective sampling against reference fixtures. |
| Engine contract | Provide a typed host binding table for vertex layouts and edge snapping, map dimensions and padding, positions and matrices, light vectors, time units, visibility and seasonal values. Rebuild province and terrain indirection, underwater scene color, shadows and scene restore as explicit GL passes. The declared buffer indices and offsets still require an independently verified packing and binding map. |
| OpenGL path | Compile at load time, keep any derived source local or in memory, and key the working program by source and variant, resource shape and backend. Preserve the OpenGL 4.3 baseline and the verified independent shader as a fallback for unsupported variants. Validate sampler orientations, mixed terrain, depth coverage and final composition in synthetic GPU fixtures before native comparisons. |

General shader translation is a separate experiment. Local Windows SDK DXC 1.8.2502.11 rejected the raw installed effect file at the effect-language declarations. It compiled separately authored modern HLSL stages to DXIL and reflected 2D and cube resource types and explicit-LOD sampling. The SDK's DXC binary reported that its SPIR-V code generation is unavailable. With a SPIR-V-enabled DXC, normalized HLSL could target SPIR-V for Vulkan and SPIRV-Cross could remap its separate samplers and textures to GLSL. Direct GL SPIR-V would require suitable OpenGL 4.6 or extension support and a module valid for OpenGL. Khronos has deprecated glslang's HLSL frontend. No translator was added, and the full translation pipeline remains untested. [DXC shader mappings](https://github.com/microsoft/DirectXShaderCompiler/blob/main/docs/SPIR-V.rst), [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross), [OpenGL SPIR-V](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_gl_spirv.txt), [glslang](https://github.com/KhronosGroup/glslang).

## OpenGL 4.3 proof

The Windows probe reads the separately installed GLSL shim, effect metadata, shared code and selected entry points into memory. It injects independent GLSL 140 stage interfaces and uniform declarations, selects the desktop variants and maps legacy texture names to current GLSL functions. It passes both stages directly to the local driver. On the Radeon RX 9070 GRE, the installed `water`, `waterunlit`, `PdxLake`, `underwater` and `terrain` stages compiled and linked in an OpenGL 4.3 core context. Both the terrain vertex-texture and vertex-height variants linked. A separate draw using the installed unlit water fragment and a synthetic depth input read red 255 for the lit case and 25 for the shadowed case.

```powershell
$probe = Join-Path $PWD 'work\eu4_glsl_probe_win.exe'
New-Item -ItemType Directory -Force (Split-Path $probe) | Out-Null
g++ -std=c++20 -O2 -static-libgcc -static-libstdc++ .\tools\eu4_glsl_probe_win.cpp -o $probe -lopengl32 -lgdi32 -luser32
python -B .\tools\probe_eu4_glsl.py "D:\SteamLibrary\steamapps\common\Europa Universalis IV" $probe
```

The proof uses stock map dimensions, logical padding of 1 and loose GLSL uniforms. It establishes compiler and stage-interface feasibility. It verifies the unlit fragment's shadow comparison with controlled data. Actual ocean, lake and terrain draws still require their full host state, including the uniform packing, vertex streams, stage-specific resources, render targets and color compositor. The probe does not run from the Mercator preview or alter its shaders.

The probe also links the installed border and WaterFoam effects. Its floating-point border fixture independently controls the two tint triplets, their mask blend, glow, shadow and terra incognita. [Border resources and readback](BORDER_RENDERING.md#installed-vanilla-border-pipeline).

Both installed scene restore variants also compile and link through the probe. The integrated preview has an independent opt-in scene restore pass with measured coastal tradeoffs. [Scene restore experiments](SCENE_RESTORE.md).

The installed sea and lake functions also matched Mercator's source-driven wave normal in a floating-point readback with the same sampler and input phase. The test checks three patch footprints at four phases and uses an unscaled-clock control. [Water normal and clock verification](WATER_WAVE_TIMING.md).

The standalone probe now compares D3D9 and OpenGL cubemap sampling on identical uploaded blocks, mip levels and sample rays. [Cross-API cubemap sampling](WATER_CUBEMAP_API.md).
