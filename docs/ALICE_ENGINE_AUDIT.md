# Alice engine audit

| Subsystem | Entry points and dependencies | Assessment and main risk |
| --- | --- | --- |
| DataContainerGenerator and IDs | `dependencies/DataContainerGenerator`, `src/gamestate/dcon_generated.txt`, generated dcon headers and `province::to_map_id` | Directly reusable. Preserve compact IDs, generated SoA access and zero/null mapping. Test widths before changing a schema. |
| SIMD and parallel simulation | `src/gamestate/system_state.cpp`, `concurrency::parallel_for`, `ve::fp_vector` | Scheduling implementation is reusable with substantial adaptation. Victoria II jobs depend on economic and population definitions. Maintain partition ordering, data alignment and deterministic reductions. |
| Module and calendar | `src/extension/game_module.hpp`, `tick_hooks.hpp`, `src/common_types/date_interface.hpp` | Minimal adaptation. Module loader populates existing state and daily hooks use a bounded date type. Calendar remains Gregorian and the driver is separate from the production UI scheduler. |
| OpenGL, GLSL and maps | `src/map/map.cpp`, `src/map/map_data_loading.cpp`, `src/map/map_borders.cpp`, shader assets | Reusable with adaptation. Feed compact province raster, terrain and validated bounds. Preserve buffers, texture packing and render state. |
| Selection and camera | `src/map/map_state.cpp`, `screen_to_map`, `get_province_under_mouse`, `map_to_screen` | Minimal adaptation. Verify origin, wrapping, aspect ratio and any hardcoded game coordinates with a synthetic display. |
| Pathfinding | `src/provinces` and `src/military` | Substantial adaptation. Graph storage can remain. Movement legality and military state require scenario-specific rules. |
| XAC/XSM and skeletal animation | `src/graphics/xac.cpp`, `src/map/map.cpp`, `compose_xsm_skinning_palette`, `xac_skinning_to_map_space` | Reusable with minimal adaptation. Preserve skeleton transforms, palette layout and texture references. Existing animation tests passed in recovery. |
| Texture and UI rendering | `src/graphics/texture.cpp`, `src/gui`, `src/window`, FreeType and HarfBuzz | Renderer is reusable. Windows and Linux entry points and game-specific widgets need separate tests. |
| Audio and music | `src/sound/sound_win.cpp`, `sound_nix.cpp`, music UI in `src/gui` | Minimal adaptation. Preserve playback and cache isolation. Music player source exists. Playback was not exercised in the launcher smoke. |
| Input and army halt | `src/gamestate/game_scene.cpp`, unmodified H-key handling | Input dispatch reusable. Army command semantics remain game-specific. |
| Scripting | `src/parsing/trigger_parsing.cpp`, `effect_parsing.cpp`, `src/scripting/triggers.cpp`, `effects.cpp` | Substantial adaptation. Retain compact bytecode and preserve operand/scope validation. Victoria II opcode behavior does not establish EU4 behavior. |
| Mods and filesystem | `src/filesystem` and `src/launcher/launcher_main.cpp` | Filesystem reusable with adaptation. The existing scenario loader and mod preparation use Victoria II conventions. |
| Saves and deterministic state | `src/gamestate/serialization.cpp`, `state::get_save_checksum`, generated data containers | Reusable with adaptation. The save loader includes a Victoria II diplomatic-points migration. Keep versioning and checksums intact and test module-specific state separately. |
| Networking and synchronization | `src/network/network.cpp`, `src/gamestate/commands.cpp`, `docker/online` | Substantial adaptation. Source shows monthly or optional daily checksums, desync reports, reload/save broadcast and SHA-256 checks on distributed mod files. Immediate recovery and multiprocess synchronization remain unverified. |
| Rust FFI | `src/parsing/rust_data_shadow.cpp`, `rust/alice-data-ffi`, imported Rust static library | Reusable at the loader boundary. Keep allocator/lifetime and ABI assumptions explicit. The simulation and renderer remain C++. |

The H-key, dedicated-server path, music UI, authored infantry transforms and integrity checks remain in place. This audit distinguishes source evidence from runtime verification.
