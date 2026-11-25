# Project Alice 1.1.4 Rust migration progress

Last updated: 2026-11-23

## Scope and safeguards

The broad Rust integration remains opt-in. The native C++ shadow mode remains
the default audit path; the Rust lexer plus narrowly scoped country registry,
country-definition, country-history, province-history, and pop-history outer
loaders are enabled by default. Existing save/mod semantics remain the reference, and a Rust FFI
error is reported as a load error rather than silently falling back after
partially applying state. Each country option can still be explicitly disabled
to restore the native implementation.

This checkout is not a Git worktree (`.git` is absent), so a verified isolated
branch/commit cannot be created here.  The build and test evidence below is
still recorded; a source checkout with Git metadata is required before the
requested branch/commit milestone can be completed.

## Completed and verified

| Area | Status | Evidence |
| --- | --- | --- |
| Unified Rust workspace | Complete | `rust/Cargo.toml` owns `alice-lexer`, `alice-script`, `alice-data`, and `alice-data-ffi`; `cargo test --workspace` and `cargo clippy --workspace --all-targets -- -D warnings` pass. |
| Lexer migration gate | Complete for the current lexer surface | `python rust/tools/check_lexer_parity.py` compared the Rust lexer against the v1.1.4 C++ reference on six project parser/asset files plus 128 binary-fuzz inputs; all tokens matched. |
| CMake feature composition | Verified | `ALICE_USE_RUST_LEXER`, `ALICE_RUST_DATA_SHADOW`, `ALICE_USE_RUST_COUNTRY_LOADER`, `ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER`, `ALICE_USE_RUST_COUNTRY_HISTORY_LOADER`, `ALICE_USE_RUST_PROVINCE_HISTORY_LOADER`, and `ALICE_USE_RUST_POP_HISTORY_LOADER` build/link the same locked Rust FFI archive. The Rust lexer and all five data-loader gates default to `ON`; shadow remains `OFF`. |
| Combined Rust lexer + data loaders | Verified and default-enabled | A clean `ALICE_USE_RUST_LEXER=ON` build with all four default Rust data-loader gates enabled compiled `tests_project` and passed the installed vanilla/GFM full-world integration suite (30 assertions in 5 cases, including the native vanilla/GFM BLAKE2b fingerprints). Its 40-day GFM deterministic run through February 9 passed 6,246 assertions with checksum `a20595…e928e`; the 180-day run through the end of June passed 28,086 assertions with the matching native checksum `7e3304…104e2`. This verifies that the lexer and data bridges share the single Rust runtime correctly in the default configuration. |
| Country registry bridge | Differentially verified, partial loader migration | Rust parses `common/countries.txt`, preserves source-order entries for diagnostics/audit, and invokes the existing native state-mutation sink through FFI. The C++ differential regression confirms equivalent tag map, identity count, filename mapping, errors, and warnings for valid, lowercase, duplicate, reserved, and malformed synthetic entries. `ALICE_USE_RUST_COUNTRY_LOADER` defaults to `ON`; setting it `OFF` selects native parsing. |
| Static country-definition outer parser | Implemented and parity-tested | Rust parses source-ordered `color`, government-color groups, `template`, `party`, and `unit_names` commands for `common/countries/*.txt`. It preserves raw party trigger and unit-name groups, and `ALICE_USE_RUST_COUNTRY_DEFINITION_LOADER=ON` sends them to the existing native state sinks. A clean fallback configuration with only this gate `OFF` (registry/history still Rust) matched the known serialized vanilla and GFM 1836 world fingerprints in the installed-data suite (23 assertions), providing full-initialization parity across this gate. This is deliberately not a claim that party-trigger compilation or template recursion is Rust yet. |
| Country-history snapshot parser | Implemented as a read-only Rust audit | `load_country_history` now preserves source-order dated-block selection for scalar `history/countries` fields: capital, colonial points, cultures, religion, government, national value, school, ruling party, civilization, and core numeric values. It counts nested/unsupported native constructs instead of guessing. A versioned read-only `alice_country_history_audit_v1` ABI exposes date-block/error summaries for the forthcoming C++ differential. `country_history_applies_dated_scalars_in_source_order`, `country_history_keeps_direct_political_settings_from_active_dates`, and `country_history_audit_selects_only_active_dates` verify both layers. The snapshot remains read-only; the separate visitor gate applies original statements through native C++ callbacks. |
| Rust country-history outer loader | Implemented behind `ALICE_USE_RUST_COUNTRY_HISTORY_LOADER`, real-world full initialization and 180-day GFM runtime parity verified | Rust selects active `history/countries` date blocks and streams every selected original assignment/group in source order through `alice_country_history_visit_v1`. C++ applies each individual statement with the established `country_history_file` parser and keeps sole ownership of game state. This covers technologies, inventions, reforms, decisions, flags, and nested native groups without duplicating their state semantics. The visitor preserves source lines and dated-block context; `country_history_visitor_preserves_active_statement_order` covers ordering, future-date exclusion, group preservation, and context. The C++ differential `Rust country history applies native state callbacks equivalently` checks native-vs-Rust dated parsing for prestige, colonial points, civilization, releasability, and diagnostics. A clean all-gates Release build and the 48-case / 8,735-assertion regression subset pass. Direct, read-only installed vanilla and GFM 1836 initialization loads pass with all gates on. The identical tests also pass in a separately configured native-history fallback build with the lexer, registry, and country-definition gates still enabled. Both paths complete country definitions/history with no Rust diagnostics or fatal scenario error; GFM loads 653 country registry entries. The native fallback's in-memory save-record BLAKE2b fingerprints (`98db35…49db0` for vanilla and `ff1684…b9fd5` for GFM) exactly match the Rust-history results, establishing full serialized-world parity for both installed 1836 initializations without writing a cache or save. The configurable GFM deterministic regression matches at 40 daily ticks through February 9 (`a20595…e928e`; native 6,242 assertions, Rust 6,243), 90 ticks through the end of March (`f26220…2861c9`; native 14,046 assertions, Rust 14,047), and 180 ticks through the end of June (`7e3304…104e2`; native 28,086 assertions, Rust 28,087). This covers the reported January and February 4–5 windows plus six monthly update boundaries. UI runtime stability remains unverified. |
| Rust province-history outer traversal | Implemented and default-enabled, full 1836 initialization and 180-day GFM parity verified | `ALICE_USE_RUST_PROVINCE_HISTORY_LOADER=ON` makes Rust choose active date blocks and stream exact source-order assignments/groups from `history/provinces/**/*.txt` through `alice_province_history_visit_v1`; the existing C++ `province_history_file` parser remains the sole state mutator. CSV province-history extensions deliberately remain native. A clean isolated Release configuration with every country gate and this gate enabled built `tests_project`; the installed vanilla/GFM Rust-data suite passed (21 assertions in 4 cases). Explicit full-world checksum comparisons against the native fallback matched vanilla `98db35…49db0` and GFM `ff1684…b9fd5`. The new gate and matching native-history fallback also completed 180 deterministic GFM daily ticks (28,086 assertions each) with the identical full BLAKE2b checksum `7e3304…104e2`, covering the reported January/February window and six monthly update boundaries. `Rust province history applies native state callbacks equivalently` adds the focused synthetic native-vs-Rust comparison for direct scalar fields and active/future date blocks (7 assertions). |
| Rust pop-history outer traversal | Implemented and default-enabled, full 1836 initialization and 180-day GFM parity verified | `ALICE_USE_RUST_POP_HISTORY_LOADER=ON` leaves native start-date directory selection and `.csv` population loading untouched. Rust parses each selected text file into complete source-ordered `province_id = { ... }` statements and streams them through native `parse_pop_history_file`, which remains the sole state mutator. Rust/FFI tests cover root-entry bytes, ordering, and source lines. With all Rust paths enabled, installed vanilla and GFM initialization matched the known world fingerprints (`98db35…49db0`, `ff1684…b9fd5`), and the 180-day GFM regression passed 28,087 assertions with checksum `7e3304…104e2`. |
| Rust OOB outer traversal | Implemented and default-enabled, full 1836 initialization and 180-day GFM parity verified | `ALICE_USE_RUST_OOB_LOADER=ON` leaves native filename/tag resolution and year-directory selection intact. Rust streams complete top-level OOB statements in source order through native `parse_oob_file`, which remains the sole state mutator for armies, navies, leaders, and relationships. Installed vanilla/GFM initialization matched the established full-world fingerprints, and the 180-day GFM deterministic regression passed 28,087 assertions with checksum `7e3304…104e2`. |
| Clean FetchContent repair | Implemented | `dependencies/DataContainerGenerator/apply_memory_commit_fix.cmake` patches the fetched dependency from source configuration, rather than depending on a generated-tree hand edit. |
| C++ regression harness | Partially verified | The test target links its required texture/LLVM pieces, stages `LLVM-C.dll`, owns compatible PCH settings, and runs 48 data-independent cases successfully with all five Rust feature gates enabled. The scenario-data cases remain unverified for the explicit reason below. |
| Malformed OOB safety | Implemented and verified | OOB regiments with no soldier-POP source are now removed immediately after parsing rather than being left in an army with an absent `regiment_source`; this prevents later monthly military code from dereferencing invalid mod data. Release build and the 46-case data-independent regression run pass. |
| GFM OOB diagnostics | Corrected | Out-of-range OOB relations remain clamped to the vanilla-compatible `[-200, 200]` interval. The warning now reports that actual interval instead of the misleading `[-200,-200]`; no loading behavior was relaxed. |
| XAC hierarchical bind transform | Implemented and regression-tested | Static XAC meshes now compose all ancestor bind transforms, including meshless skeleton roots. `XAC bind transforms include ancestors without meshes` verifies inherited translation and guards the homogeneous-matrix composition. |
| Vanilla infantry XAC/XSM compatibility | Implemented and regression-tested | The XAC binary reader now permits a final object ending exactly on a chunk boundary and validates length-prefixed strings before consuming them. The skinning parser also consumes complete trailing influence ranges in Victoria II assets when a mesh header underreports the count, avoiding chunk desynchronization. `Victoria II infantry clips match their XAC skeleton`, run with `ALICE_TEST_VIC2_ROOT`, parses the vanilla `generic_euro_infantry.xac` plus `infantry_idle_1.xsm`, `infantry_moving.xsm`, and `infantry_attack.xsm`, samples each clip, and composes each palette against the same skeleton. Every installed-infantry influence now has a valid direct skeleton-node ID and every range is in bounds. `extract_xac_vertex_skinning` selects and normalizes the four strongest valid influences with a deterministic identity fallback for malformed mod data. `sample_xsm_pose` now samples position tracks and normalized shortest-path quaternion interpolation. `compose_xsm_skinning_palette` now derives parent-first GPU-ready matrices as `global_pose * inverse(global_bind_pose)` and returns identity for a singular authored bind matrix; its regression verifies bind-pose identity, animated-parent propagation, and singular-bind containment. The focused installed-asset suite passes 2,760 assertions in 7 cases. |
| Infantry GPU skinning render path | Implemented; build and asset-regression verified, visual verification pending | The map now loads the vanilla `generic_euro_infantry.xac` plus idle, moving, and attack XSM clips into an infantry-only skinned VBO. Vertices carry four normalized XAC influences. Infantry chooses attack while its army participates in a battle, movement while it has a path, and idle otherwise; the existing frame timer samples that selected clip and uploads its 33-node palette to an isolated 64-bone shader palette. Static map props, cavalry, artillery, and ships remain on the original VBO/shader. Missing, malformed, or oversized mod assets fall back to idle or the original static infantry model instead of disappearing. Release `Alice.exe` and `tests_project` build; the focused installed-asset/XAC/event regression passes 2,765 assertions in 8 cases. A live scenario screenshot is still required before claiming the visible T-pose is resolved. |
| Event option command safety | Implemented and regression-tested | The UI validates an event row's signed index, array bounds, and non-empty option before it can enqueue a command or close its event window. All four `event::take_option` overloads now reject `opt >= options.size()` before indexing. A valid choice still follows the deterministic route: UI → queued command → matched pending event removal → effect execution. Removing the matching pending event before the effect means a duplicate queued command cannot execute that effect again. The focused `tests_project.exe "[events]"` regression passes 5 assertions: the former end-index case leaves the event pending; a valid option executes a real compiled `world_wars_enabled = yes` effect and consumes the event; replaying it does not execute that effect again. |

## Important migration boundary

The Rust **country registry** bridge plus static country-definition outer parser
are not yet a fully parity-proven country loader. Country templates and party
triggers still use their established native sub-parsers. The optional Rust
country-history gate owns whole-file outer traversal and date selection but
delegates individual original statements to native field/group parsers, so
scenario initialisation and world-state construction remain native C++.

Do not describe the country loader as authoritative until those paths are
migrated and are shown equivalent on real vanilla and GFM data. The next
loader milestone is a C++ native-vs-Rust country-definition differential using
real data, then country-history parsing behind the same explicit feature gate.

## Test status and current blocker

The current filtered data-independent run contains 48 cases / 8,735 assertions, all passing in
the configuration with every Rust feature gate enabled, including the
native-vs-Rust country-registry differential and the XAC hierarchy regression.
Three malformed/stale scripting
fixtures were corrected before that run:

- `effect scope recursion` lacked one `define_general` payload cell and had
  stale enclosing sizes.
- `effect op fusion` expected generic wrappers that the optimizer is designed
  to remove.
- `effect with limit` now explicitly selects the documented
  vanilla-compatible universal `any_country` mode for that regression case.

The deterministic simulation cases require a supplied compatible Victoria II
data root or a versioned generated fixture. With the supplied local vanilla
root, `sim_none` passed through all five Rust gates. That legacy test helper
generated the regenerable `tests_scenario.bin` cache in the supplied game
root. The dedicated GFM integration test avoids that helper: it mounts the
base root plus GFM's descriptor replacement paths and calls
`load_scenario_data` directly, so it writes no cache, save, or mod file.

## Compatibility and rendering follow-ups

- The scripted-effect test now covers the vanilla-compatible branch explicitly
  without changing Project Alice's documented divergent default.
- The reported troop “T-pose” had a concrete renderer limitation: strategic
  models were flattened into static XAC triangles with only position/normal/UV
  attributes. Infantry now has an isolated dynamic skinned-VBO and palette
  shader path; visual runtime confirmation is still required before claiming
  the visible issue resolved. Cavalry and artillery remain separate follow-up
  model families; infantry idle, movement, and combat selection are wired.
- The installed vanilla and GFM January 1836 scenarios now have matching full
  serialized-world fingerprints across the Rust-country-history and native
  history-fallback builds, while retaining the Rust registry and
  country-definition gates. The GFM fingerprints still match after 180
  deterministic daily ticks through the end of June, including the reported
  January and February 4–5 windows and six monthly update boundaries. UI
  runtime stability is still required.
- The built all-gates `Alice.exe` was also launched successfully as the actual
  game process when passed the existing `tests_scenario.bin` from the Victoria
  II working directory, producing a targetable `Project Alice` window. A
  no-argument start intentionally delegates to `launch_alice.exe` and exits;
  that handoff is not a runtime crash. This confirms process/UI startup only,
  not interactive gameplay stability.
- The strategic-unit T-pose has a confirmed renderer-side cause. The map model
  loader parses XAC meshes but immediately flattens their vertices into the
  static-mesh vertex buffer; it discards skinning influences and never loads an
  XSM, samples a pose, composes bone matrices, or uploads a palette to a
  shader. The XAC/XSM parser compatibility work is therefore necessary but
  cannot animate troops by itself. A correct fix requires a separate dynamic
  skinned-mesh buffer, per-frame pose/matrix upload, and a shader skinning path;
  merely changing the asset parser or hiding models would not solve the defect.
- The CPU prerequisite for that renderer work now exists: `compose_xsm_global_pose`
  composes sampled XSM local transforms through the XAC parent hierarchy into a
  parent-first matrix palette. `XSM pose composition inherits animated parent
  transforms` verifies an animated root affects its child; the focused XAC/XSM
  regression group passes 22 assertions in 4 cases when the installed Victoria
  II infantry XAC/XSM asset fixture is enabled. This helper intentionally
  does not alter the static map VBO yet; GPU vertex attributes, inverse-bind
  matrices, palette upload, and shader skinning remain required for visible
  animation.

- The isolated infantry GPU implementation now supplies those previously
  missing attributes and palette upload steps for the known vanilla idle,
  movement, and attack clips. A live army selects attack in battle, movement
  with a path, and idle otherwise. It has not yet been visually inspected in a
  running scenario, so the final acceptance claim remains deliberately pending.
  Cavalry and artillery remain separate follow-up model families.

- **GPU skinning identity-palette diagnostic — implemented, compiled, tested,
  deployed; visual result pending.** `ALICE_SKINNING_MODE=static` retains the
  original static infantry renderer, `identity` sends one exact identity matrix
  per skeleton node through the skinned VBO/shader path, and `animated` (or an
  unset variable) uses the existing sampled palette. This deliberately changes
  no quaternion or bone-composition code: its purpose is to establish whether
  corruption first appears before or after the GPU palette. The diagnostic
  build's `Alice.exe` SHA-256 is
  `EF6D6193A0783B20681D954A2A9635FE259DC3A03CA896D112F5F66A2EA3CE76` in
  both the build and deployed Victoria II installation. The deployed skinned
  shader matches source at SHA-256
  `7D0B77752938485EAB86BFCDAAF3EF06D94E10F0527D4DAE61388FA40BEDA34D`.
  `Launch-Alice-Skinning-Diagnostic.ps1` launches a selected mode without
  changing the user's global environment. The XAC/XSM suite passed 2,760
  assertions in 7 cases for this build. The next required executable action is
  a same-scenario static-versus-identity screenshot comparison; do not alter
  transform mathematics until that result is obtained.

- **GPU skinning controlled-stage result — active diagnosis, not fixed.** The
  captured live `animated` render is deformed, while the first identity test
  established that the initial skinned VBO had retained XAC mesh-local vertex
  positions rather than the fully baked bind-space positions used by the
  original static renderer. `map.cpp` now bakes a private copy of the XAC
  actor with that original renderer path and uploads those bind-space positions
  for the skinned VBO, preserving untouched bone metadata and weights. No
  quaternion, hierarchy, inverse-bind, or shader-matrix mathematics changed.
  The diagnostic now exposes all controlled modes: `static`, `identity`,
  `bind`, `onebone`, and `animated`; `onebone` supports
  `ALICE_SKINNING_BONE=<node index>` and applies a fixed +5 X translation to
  precisely one palette entry. This isolates VBO/attribute/index/weight errors
  from bind-palette and sampled-animation errors. The currently deployed
  executable is SHA-256
  `46A20F1A0A322C30F3AD0CBA42F4608F7391BCEA885651A36FE3798C85EB8C76`.
  The required next observation is the same-scenario identity-versus-bind
  comparison: both must be intact before examining the one-bone and sampled
  stages.

- **Static-triangle parity correction — implemented, compiled, tested,
  deployed; mode-labelled visual confirmation pending.** The first bind-space
  GPU capture still contained enormous shards because the skinned loader emitted
  every visual-mesh triangle while the static infantry import applies its
  `elim_factor[11]` standing-plane filter. The skinned loader now applies that
  exact same three-vertex filter after bind baking and before VBO insertion.
  The live installed-asset suite passes 4,873 assertions: it validates all
  loaded XAC influence IDs/ranges, 33-bone bind-palette identity within
  `1e-4`, and finite sampled idle/move/attack palette entries. The deployed
  executable SHA-256 is
  `5AE5F2C506D2C4ECE7C0025CC6A3378F67E27503A4D681E2A8EFF5BAC8A06B31`.
  A read-only capture of the installed game no longer showed giant geometry at
  map scale, but the inherited diagnostic environment could not be determined
  from the process; this is not accepted as identity, bind, or animation
  verification.

- **True GPU raw-stage diagnostic — implemented, compiled, deployed; visual
  result pending.** `ALICE_SKINNING_MODE=raw` now takes the same skinned VBO,
  VAO, draw count, skinned shader program, and map/world-placement path as the
  animated infantry renderer, but the vertex shader assigns `world_pos` directly
  from `vertex_position`. It never evaluates bone indices, weights, or palette
  matrices. This is deliberately distinct from the original static renderer.
  The corresponding shader uniform is set only after the skinned shader is
  bound. Deployed `Alice.exe` SHA-256:
  `558B6EB2FA05FD9CC0032D80AC36B18753E1779F4C320CE1324828F79ABD09BA`;
  deployed shader SHA-256:
  `E01253EF5BD6E30651CBBEE6778C81591FB0DAEBAD49EA951A7649BA2CE8D2E1`.
  The required next observation is a same-camera `raw` screenshot. Its result
  determines whether the first corruption stage is the GPU vertex stream or
  skinning inputs; no quaternion or palette mathematics should change first.

- **Skinning input-stage root cause — fixed and visually confirmed for weighted
  identity.** `raw` and `weights` both rendered an intact infantry mesh, while
  the former float `vec4` bone-ID attribute corrupted weighted identity. The
  VBO now stores `glm::uvec4`, VAO location 3 uses
  `glVertexAttribIFormat(... GL_UNSIGNED_INT ...)`, and GLSL consumes `uvec4`.
  The user’s deployed identity screenshot is intact, proving palette addressing
  is now correct for the same VBO, weights, palette upload, shader, and draw
  path. Deployed executable SHA-256:
  `EBA62B59CB49ACE7EDC4D4E280C8B2FFA139C6685E5596EFF6BD5D5C91608E36`.
  Remaining acceptance work is controlled bind-pose and full sampled
  idle/move/attack visual verification; do not alter matrix or quaternion
  mathematics before those stages establish an actual failure.

## Next verified steps

- **Sampled XSM skinning component-order correction — implemented, compiled,
  tested, deployed; visual verification pending.** Controlled live captures
  established that `static`, `raw`, `weights`, `identity`, and `bind` render
  intact infantry, while only `animated` explodes. This ruled out VBO layout,
  index buffers, vertex attributes, weights, bind-pose construction, inverse
  binds, palette upload, and GLSL skinning. Asset probes then showed that XAC
  node rotations and XSM pose/key rotations both serialize as `(x, y, z, w)`.
  `compose_xsm_global_pose` was reordering a sampled XSM quaternion before
  passing it into `local_matrix`, which already performs the established
  XAC-to-GLSL conversion. That double conversion corrupted the sampled pose.
  `src/graphics/xac.cpp` now preserves the parsed XSM component order. The
  regression suite adds a non-identity matching XAC/XSM transform test and
  corrects the existing fixtures to use XAC/XSM identity `(0,0,0,1)`.
  `tests_project.exe` passes the focused test (17 assertions) and `[xac]`
  suite (4,890 assertions, 8 cases). Deployed `Alice.exe` SHA-256:
  `5FFFCD70431FB1561570C2246482028E26F9BE9255C6625E0F00FBC755048479`;
  deployed shader SHA-256 remains
  `A5BCA2A63C9BD68C75F2F049E5576A1E29AE852C7B64991272B0FF52BCD27449`.
  The previous installed executable was retained as
  `Alice.exe.bak-20261123-004116`. Launch `animated` and verify intact idle,
  movement, and attack infantry before marking this visually confirmed.

- **Sampled-channel isolation build — implemented, compiled, tested, deployed;
  visual result pending.** Recent animated captures show a substantial
  improvement over the original full-screen spikes, but remaining limb and
  attachment displacement means the sampled stage is still not acceptable.
  `ALICE_SKINNING_MODE=animpos` and `animrot` now take the exact animated
  XSM->hierarchy->palette->GPU path while respectively keeping rotations or
  positions at their XAC bind value. This adds no permanent transform change.
  The `[xac]` suite still passes all 4,890 assertions. Deployed executable
  SHA-256: `42B687AA2721587B9AFC5AB70BAC7DA65A0C576D16807E0087F76B79AC58C2B2`;
  matching shader SHA-256:
  `A5BCA2A63C9BD68C75F2F049E5576A1E29AE852C7B64991272B0FF52BCD27449`.
  Previous executable backup: `Alice.exe.bak-20261123-004649`. Next required
  evidence: same-scene captures of `animpos` and `animrot`; do not make a
  further animation-math change until those identify the failing channel.

- **Rotation-channel diagnosis — implemented, tested, deployed; visual result
  pending.** `animrot` reproduced the deformation with all XSM translations
  held at XAC bind values, proving that the remaining defect is in rotation
  interpretation rather than vertex data or sampled positions. A rotated-parent
  static-parity regression test now guards palette hierarchy multiplication;
  it passes along with `[xac]` (4,894 assertions, 9 cases), and prevented an
  incorrect order reversal from reaching deployment. The new `animdelta` mode
  applies each sampled XSM rotation relative to that clip's own `bindPose`
  onto the XAC actor rotation. This is diagnostic only and equals the intact
  actor pose when sampled rotation equals clip bind rotation. Deployed
  executable SHA-256: `1D92D129D4B82488055F3E3BB6FEC25B0FDA874925BCF3A639F5222E3E05F2CF`;
  backup: `Alice.exe.bak-20261123-010032`. Required next evidence: an
  `animdelta` capture before adopting this transform path as the real fix.

1. Add a versioned scenario fixture contract so deterministic simulation tests
   do not need to generate their cache in a supplied game root.
2. Exercise interactive game UI runtime and investigate remaining rendering or
   runtime defects before enabling the history gate by default.
3. Exercise a controlled longer GFM runtime path and investigate any remaining
   crash separately from the now-passing deterministic February 9 path.
4. Visually validate idle, moving, and attack infantry animation in a running
   scenario, then expand the skeletal path only after that acceptance check.

## Original Victoria II infantry animation restoration — 2026-11-23

- **Implemented:** The installed original asset mapping was inventoried from
  `D:\SteamLibrary\steamapps\common\Victoria 2\interface\avatars.gfx`.
  `GenericInfantry` and `FrenchGCInfantry` use their respective XAC actors with
  `infantry_idle_3.xsm`, `infantry_moving.xsm`, and `infantry_attack.xsm`.
  The XSM parser no longer discards serialized scale or scale-rotation bind
  data and key tracks. Rigid meshes with no influence records now inherit the
  XAC node that owns the mesh rather than bone zero.
- **Root cause addressed:** The original XSM clips have a serialized clip bind
  skeleton that is not numerically identical to the XAC actor bind skeleton.
  Applying sampled clip locals directly to the actor (or hand-composing a
  quaternion delta) is therefore not faithful and causes limbs/attachments to
  separate. The normal `animated` path now uses the tested retarget palette
  `actorBind * inverse(clipBind) * clipSample * inverse(actorBind)`, which is
  identity at the original clip bind pose by construction.
- **Compiled:** `Alice.exe` and `tests_project.exe` rebuilt successfully.
- **Tested:** `[xac]` with `ALICE_TEST_VIC2_ROOT` pointing to the installed
  Victoria II game passes **5,646 assertions in 11 cases**, including the real
  infantry idle/move/attack compatibility scan, scale-channel sampling,
  rigid-attachment ownership, and a nonmatching clip-bind retarget regression.
- **Deployed:** `D:\SteamLibrary\steamapps\common\Victoria 2\Alice.exe`
  SHA-256 `D714B9F1582CC5601BFCBCA2C7D55E908CC7CF1D6AED26209F0816FCE2D19A39`
  matches the verified build. The replaced executable is recoverable as
  `Alice.exe.before-xsm-retarget-20261123-013913.bak`. No shader changed in
  this revision.
- **Visually verified in-game:** **Pending.** The exact deployed default
  animation path must be checked for original idle, movement, and attack. Do
  not mark this fixed from compilation or parser tests alone.

## Original Victoria II avatar resolution — 2026-11-23

- **Implemented:** Country `graphical_culture` is now retained in runtime
  state by both the C++ country parser and the selectable Rust country loader
  FFI sink. `interface/avatars.gfx` is parsed from the active filesystem
  overlay, including original actor XAC files, idle/move/attack XSM clips,
  materials, and attachment declarations. Infantry draw calls resolve
  `army controller -> national identity -> graphical_culture ->
  <culture>Infantry`, with `GenericInfantry` only as the asset-defined
  fallback. Each resolved actor owns a cached XAC-derived VAO/VBO, texture,
  clips, pose, and palette; map draws bind that resource rather than the old
  single generic actor.
- **Compiled:** `Alice.exe` rebuilt successfully after the actor-cache and
  per-army binding change.
- **Tested:** Rust country/FFI tests: 26 passed. Installed-asset `[xac]`
  regression suite: **7,197 assertions in 11 cases** passed.
- **Deployed:** `D:\SteamLibrary\steamapps\common\Victoria 2\Alice.exe`
  SHA-256 `DA21B11885D67EC93EAB628CF0117A15107DF781CAC99671F9C49D939384F0EA`
  matches the verified build. Backup:
  `Alice.exe.before-country-actors-20261123-024250.bak`. The animated-mode
  launcher was started from the deployed installation.
- **Visually verified in-game:** **Pending.** Confirm France, Prussia,
  Britain, and Russia select intact original actor appearances and that idle,
  moving, and attack animations remain intact. This must be observed in the
  launched installed build before claiming the avatar/animation fix complete.

## Actor-cache visibility guard — 2026-11-23

- **Cause under investigation:** a selected country actor can be absent,
  empty, non-finite, or textureless after resource-cache construction. Before
  this revision that condition could reach the skinned draw path and make a
  unit invisible with no safe recovery.
- **Fix:** the per-army skinned bind now rejects zero VAO/VBO/draw-count,
  oversized/empty/non-finite palettes, and missing textures. It falls back to
  the established visible generic texture where available and otherwise to the
  static renderer rather than issuing an invalid skinned draw.
- **Tested:** installed-asset `[xac]`: **7,197 assertions in 11 cases** pass.
- **Deployed:** executable SHA-256
  `674DE4B405E76D40A93C56983D6C7773D610E6F2E0F66BD19FCB2F290CC2BA11`
  matches the installed `Alice.exe`; animated launcher recorded the same hash
  at 2026-11-23 02:52 Eastern. Previous executable backup:
  `Alice.exe.before-visibility-guard-20261123-025127.bak`.
- **Visual verification:** pending in the running installed game. The guard
  makes invalid actor resources visibly fall back instead of disappearing;
  it does not itself prove the selected actor's appearance is correct.

## Direct installed-build diagnostic launch — 2026-11-23

- **Implemented:** `Launch-Alice-Direct-Diagnostic.ps1` launches `Alice.exe`
  directly with the newest generated scenario from `Documents\\Project
  Alice\\scenarios`, deliberately bypassing `launch_alice.exe`. It records
  the selected skinning mode, scenario filename, executable hash, and skinned
  shader hash in `Alice-Skinning-Diagnostic.log`. It does not modify the
  original Victoria II launcher, assets, or user data.
- **Verified:** the deployed script matches the source script hash and started
  `Alice.exe tests_scenario.bin` directly in `animated` mode. The installed
  executable reached the 1836 country-selection screen, selected France, and
  entered the in-game map. This establishes that the prior apparent early exit
  was the diagnostic script waiting semantics, not an Alice crash.
- **Use:**
  `& 'D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Launch-Alice-Direct-Diagnostic.ps1' animated`
  (replace `animated` with any supported diagnostic mode).
- **Visual verification:** only launch/map entry is confirmed. A close-up of
  the actual 3D French unit model, plus original-actor appearance and motion,
  remains required before claiming the infantry fix complete.

## Original actor diffuse-texture resolution — 2026-11-23

- **Cause:** the country-specific actor cache was requesting material textures
  such as `french_infantry_diffuseDiffuse.dds`.  XAC material layers already
  store the complete texture stem (`french_infantry_diffuse`), so this path did
  not exist and the runtime fell back to a generic texture.  The actor scale
  from `EMFXActorType` was also discarded in favour of the generic model's
  fixed scale.
- **Implemented:** avatar definitions now retain their original `scale`; each
  actor resource applies it when building its VBO.  Texture lookup now checks
  real existing files, first using `<XAC-material-stem>.dds`, then compatible
  legacy spellings and actor-name fallbacks.  This resolves original files such
  as `gfx/anims/french_infantry_diffuse.dds` without fabricating textures.
- **Compiled:** `Alice.exe` rebuilt successfully.
- **Tested:** installed-asset `[xac]` regression suite: **7,197 assertions in
  11 cases** passed with `ALICE_TEST_VIC2_ROOT` set to the installed game.
- **Deployed:** installed `Alice.exe` SHA-256
  `1AF92A27B2B72A174C7D0C712A844859B6EB330338BBC7DC82114F3939161DB7`
  matches the verified Release build. The immediately previous executable is
  preserved as `Alice.exe.before-avatar-texture-20261123-032240.bak`.
- **Visually verified in-game (partial):** direct deployed Alice was launched,
  France was selected, and the camera was taken to maximum map zoom over
  Franche-Comté. The same camera area was then inspected in the preserved
  original `v2game.exe`. The brown infantry/flag silhouettes match at that
  zoom and angle, so they are not evidence by themselves of a generic-texture
  fallback. This confirms scenario entry and close-map visual parity for that
  static view. Animated idle/move/attack behavior and country-specific uniform
  details still require a dedicated close-avatar visual pass.
- **Regression coverage expanded:** `tests/xac_tests.cpp` now loads the four
  original country actors (`french_infantry`, `british_infantry`,
  `Prussian_Infantry`, and `russian_infantry`), verifies each has an authored
  diffuse-material stem whose real DDS exists, and checks that the shipped
  infantry idle clip has skeleton tracks compatible with each actor. The
  installed-asset `[xac]` suite now passes **12 cases / 7,229 assertions**.

## France live actor-selection and duplicate-pass audit — 2026-11-23

- **Implemented:** Scenario binaries generated before runtime
  `graphical_culture` storage can now recover that value from the active
  `common/countries.txt` country definition on demand. This preserves mod
  overlays and does not introduce a hardcoded country-to-model table. Actor
  diagnostic output was corrected to write real lines and de-duplicated to one
  record per resolved actor. The static mesh-17 infantry shadow pass is now
  suppressed whenever the GPU-skinned infantry pass is active; it remains
  available in explicit static fallback mode.
- **Cause/evidence:** The previous logged France session selected
  `GenericInfantry` because its saved `tests_scenario.bin` did not contain the
  newly introduced runtime-only graphical-culture vector. The new direct
  France session recorded `FrenchGCInfantry`,
  `gfx\\anims\\french_infantry.xac`, and
  `gfx\\anims\\infantry_idle_3.xsm` in the *executing* renderer path. This
  proves the installed 1836 runtime is now selecting France's original actor,
  rather than only constructing it in the cache.
- **Compiled:** `Alice.exe` and `tests_project.exe` rebuilt successfully.
- **Tested:** Installed-asset `[xac]` suite passes **12 cases / 7,229
  assertions** with `ALICE_TEST_VIC2_ROOT` pointing at the actual Victoria II
  installation.
- **Deployed:** `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe`
  SHA-256 `4540950468A04EF759DE42EC38B305418CA383CA33F0469856ECAAC2AD5E99E2`
  matches the rebuilt executable. The prior executable is recoverable as
  `Alice.exe.before-shadow-pass-fix-20261123-041147.bak`.
- **Visually verified in-game:** France was selected and loaded from the
  deployed executable; the map was zoomed to unit scale. The French actor
  selection itself is verified by the live diagnostic log. The visible brown
  markers that remain in the same province come from the separate legacy
  cavalry/support paths, not from the selected French infantry path; their
  rendering must not be used as evidence that `FrenchGCInfantry` fell back.
  Full original-avatar completion remains **pending** until a close moving and
  attacking infantry pass is performed and the independent cavalry/support
  renderers are audited.

## Original attachment-definition regression — 2026-11-23

- **Implemented/tested:** Added an installed-asset regression test that reads
  the authentic `FrenchGCInfantry` declaration from `interface/avatars.gfx`,
  confirms its original `french_infantry.xac` actor, `InfantryShadowblob`
  attachment at `Root`, and resolves the shipped shadow actor resource.  The
  test deliberately handles the loose whitespace formatting of the original
  file rather than assuming a reconstructed definition format.
- **Compiled:** `tests_project.exe` rebuilt successfully.
- **Tested:** `tests_project.exe [xac] -r compact`, with
  `ALICE_TEST_VIC2_ROOT` set to the installed Victoria II directory, passed
  **13 cases / 7,239 assertions**.
- **Deployed:** no runtime binary or shader source changed in this test-only
  increment; the deployed `Alice.exe` remains the verified
  `4540950468A04EF759DE42EC38B305418CA383CA33F0469856ECAAC2AD5E99E2` build.
- **Visually verified:** a new direct scenario run was started for country
  selection and close-unit inspection. The main-menu transition is currently
  loading map resources, so this is not yet marked as a completed visual
  scenario verification.

## Live France / original-Victoria comparison — 2026-11-23

- **Visually verified in-game:** The deployed `Alice.exe` was started directly
  into `tests_scenario.bin`, France was selected, Play was activated, and the
  camera was zoomed with the game's Page Up control to unit scale.  The
  preserved original `v2game.exe` was then inspected at the same loaded France
  scenario and close-map view.  The brown/black infantry-and-flag marker next
  to the `12.0K` counter appears in both executables with the same placement.
  It is therefore an original legacy presentation element, not evidence that
  the deployed Alice actor selector reverted to GenericInfantry or that the
  current GPU skinning path alone created that marker.
- **Runtime evidence:** The Alice session's `Alice-Avatar-Diagnostic.log`
  records `selected_actor=FrenchGCInfantry`,
  `xac=gfx\\anims\\french_infantry.xac`, and the original
  `infantry_idle_3.xsm` clip.  This is a live renderer-path observation, not
  merely an asset-cache assertion.
- **Outstanding:** This comparison does not certify the animated avatar's
  idle, movement, or attack deformation.  Those require a focused actor-only
  inspection; the original executable remains untouched and Alice's installed
  executable remains running for that follow-up.

## Country-specific raw-avatar triangle alignment fix — 2026-11-23

- **Root cause implemented:** The country-specific actor resource cache in
  `src/map/map.cpp` was applying the standing-plane filter to individual
  vertices.  Because the actor path uses `glDrawArrays(GL_TRIANGLES)`, a
  rejected single corner left an incomplete triple and caused every later
  vertex to be grouped into the wrong triangle.  This defect exists before
  palette upload or XSM sampling and accounts for raw-mode giant shards.
  The cache now evaluates all three baked vertices first and emits either a
  complete triangle or none, precisely matching the established static
  importer's clipping contract.
- **Files changed:** `src/map/map.cpp` (whole-triangle filtering for the
  actor-specific skinned VBO), plus the existing direct scenario harness in
  `src/gamestate/game_scene.cpp` and `src/gui/gui_nation_picker.hpp` used for
  reproducible installed-game visual checks.
- **Compiled/tested:** Rebuilt `Alice.exe` and `tests_project.exe`; installed
  original-asset `tests_project.exe [xac] -r compact` passed **13 cases / 95
  assertions** in this build invocation.
- **Deployed:** `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe`
  SHA-256 `EC5B46A98FF96EFEC9DFEEA40B9AD55DB522EEE63A2D02094CFAFBC7E7B1DC14`
  matches the rebuilt executable.
- **Visually verified in-game:** The matching deployed executable entered the
  1836 France scenario directly through the opt-in test harness and rendered
  the raw actor path at map scale without the prior giant malformed shards.
  This validates the raw VBO's triangle stream at that scale, but it does
  **not** certify idle/move/attack deformation.  Next action is a close-range
  animated French actor pass with this clean raw stream as baseline.

## Original XAC/XSM quaternion convention restoration — 2026-11-23

- **Root cause implemented:** Real installed Victoria II assets establish that
  XAC and XSM quaternions are serialized as `(x, y, z, w)`: their identity
  transform is `(0, 0, 0, 1)`.  The dynamic GPU-palette local-transform
  builder incorrectly treated the first component as `w`.  It therefore could
  not match the existing static XAC `finish()` transform and generated the
  wrong animated skeleton even though raw and identity palette diagnostics
  were intact.
- **Files changed:** `src/graphics/xac.cpp`.  The XSM local-matrix conversion
  now reproduces the established static XAC formula exactly and writes its
  transpose only for GLSL column-major storage.  This is a convention repair,
  not a replacement animation or a synthetic skeleton.
- **Compiled:** `Alice.exe` and `tests_project.exe` rebuilt successfully.
- **Tested:** The installed-asset `[xac]` suite was rerun with
  `ALICE_TEST_VIC2_ROOT=D:\\SteamLibrary\\steamapps\\common\\Victoria 2`
  and passed **13 cases / 7,239 assertions**.  The test dump records the
  authentic French XAC/XSM identity values and original `infantry_idle_3.xsm`
  tracks used to establish the convention.
- **Deployed:** `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe`
  SHA-256 `BF454CD239EE88471012377C39A6007DA69C117341E68B517A52B151C5BDAFA2`
  matches the rebuilt executable.
- **Visually verified in-game:** The deployed executable directly loaded the
  France 1836 scenario and the camera was zoomed to the Paris `12.0K` army.
  Its animated French soldier rendered as an intact connected model, with no
  exploded triangles or detached body parts.  The preserved original
  `v2game.exe` was inspected at the same close France view and showed the
  same raised-arm idle frame and marker placement.  Thus the arm position is
  an original idle-frame appearance, not the former skinning corruption.
- **Remaining verification:** Movement and combat state transitions still
  need a deliberate in-game triggering pass before original-animation parity
  can be marked complete.

## Original movement and attack XSM visual verification — 2026-11-23

- **Implemented:** Added two strictly opt-in diagnostics in `src/map/map.cpp`:
  `ALICE_ANIMATION_STATE=move|attack` selects the resolved actor's original
  movement or attack XSM, and `ALICE_ANIMATION_TIME=<seconds>` fixes the clip
  sampling time.  Neither variable changes normal gameplay: without them,
  the existing path/battle state continues to select idle, movement, and
  attack clips.  They provide reproducible installed-game animation samples
  without synthesizing animation data.
- **Compiled:** `Alice.exe` rebuilt successfully.
- **Tested:** Installed-asset `[xac]` regression suite passed **13 cases /
  7,239 assertions** after deployment preparation.
- **Deployed:** `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe`
  SHA-256 `F97FE8552915371C2D9BEDC15BD25476D0308C1F31DC53A28621CCC407F0CF35`
  matches the current rebuilt executable.
- **Visually verified in-game:** The deployed executable directly loaded the
  France 1836 scenario and was zoomed to the Paris `12.0K` army.  The original
  `infantry_moving.xsm` at 0.5 seconds produced an intact connected pose that
  differs visibly from its start frame.  The original
  `infantry_attack.xsm` at 1.0 seconds likewise produced an intact distinct
  raised-arm attack frame.  Neither sample had the prior exploding triangles,
  detached limbs, invisibility, or T-pose regression.
- **Checkpoint caveat:** The supplied Project Alice source directory has no
  `.git` metadata, so a source-control commit cannot be created there.  The
  deployed executable hash and this document are the reproducible checkpoint.

## Prussian actor direct-load verification — 2026-11-23

- **Runtime actor selection:** The deployed build was launched directly into
  Prussia's 1836 scenario using the opt-in `ALICE_AUTOSTART_TAG=PRU` harness,
  then zoomed to a live Prussian army.  The active renderer's diagnostic log
  resolved `PrussianGCInfantry` to
  `gfx\\anims\\Prussian_Infantry.xac` with the original
  `gfx\\anims\\infantry_idle_3.xsm` clip.
- **Visually verified in-game:** Multiple Prussian map armies were visible at
  close zoom as intact, connected animated soldier meshes.  No unit was
  invisible, exploded, stretched, or T-posed.  This is a direct running-game
  check of the country-specific actor path, not just an asset-load assertion.
- **Deployed build:** `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe`
  SHA-256 `F97FE8552915371C2D9BEDC15BD25476D0308C1F31DC53A28621CCC407F0CF35`.
- **Material evidence:** The runtime resource diagnostic for the same actor
  reports `texture=Prussian_Infantry_Diffuse.dds`, a present installed asset
  alongside `Prussian_Infantry.xac`; it did not take the generic-material
  fallback.  The real-asset test suite separately covers French, British,
  Prussian, and Russian actor XACs, authored diffuse material layers, and
  compatible original idle tracks.
- **Remaining fidelity work (not claimed complete):** `avatars.gfx` attachment
  declarations are parsed, and the original infantry shadow contract is
  regression-tested, but generic independent attachment rendering is not yet
  implemented.  The installed `ZuluGCInfantry` definition, for example,
  declares both `InfantryShadowblob` and `ZuluGCSpear` at `Right_Hand`.
  Country actor body meshes, authored materials, and original clips are
  deployed and verified; attached actors still require their own render pass
  before full equipment-parity can be claimed.

## Preserve all original avatar attachments — 2026-11-23

- **Root cause fixed:** `avatar_actor_definition` only retained one `attach`
  block.  The installed `ZuluGCInfantry` actor has both `InfantryShadowblob`
  and `ZuluGCSpear`, so the second authored attachment was discarded during
  parsing before a renderer could use it.
- **Files changed:** `src/map/map.hpp`, `src/map/map.cpp`.  The actor model now
  contains an attachment vector, and the `avatars.gfx` loader brace-matches
  every `attach = { ... }` group.  This preserves all original attachment
  names and nodes, including mod-added groups, without fabricating assets.
- **Compiled and tested:** Rebuilt `Alice.exe` and `tests_project.exe`.
  Installed-asset XAC/XSM suite passed **13 cases / 7,239 assertions**.
- **Deployed:** Backed up the previous executable as
  `Alice.exe.before-attachment-parser-20261123-073528.bak`; deployed
  `Alice.exe` SHA-256
  `89F4163E0015CA632810AE1B16EA11A3C3979B2F63CB24EAA268D04A58EF81E4`,
  matching the built executable.
- **Visual status:** This is a data-preservation correction only and does not
  yet draw arbitrary attached actors.  Existing verified infantry body,
  uniform, and original idle/move/attack checks remain applicable; attachment
  rendering still needs a dedicated, visually verified render pass.
- **Exact-build smoke test:** The deployed `89F4163E...58EF81E4` executable
  was then launched directly as Prussia and zoomed to the Stralsund `21.0K`
  army.  Its `PrussianGCInfantry` body model remained visible, intact, and
  animated.  The temporary Alice process was closed after inspection; the
  separate original `v2game.exe` reference process was not touched.

## Attachment parser diagnostic hardening — 2026-11-23

- **Implemented:** `ALICE_AVATAR_DIAGNOSTICS` now appends each cached infantry
  actor's complete parsed attachment list (`name@node`) to its resource line.
  This is a diagnostic-only addition to `src/map/map.cpp`; it does not change
  actor selection, skinning, textures, or animation sampling.
- **Compiled and deployed:** Rebuilt `Alice.exe` and deployed SHA-256
  `08022DB276BD3879F998255AEC7F5261CB4821BEF3A5DAA4A728DD0A2FDD2625`,
  verified equal to the build output.  The deployed binary was inspected and
  contains the new `attachments=` diagnostic marker.
- **Evidence boundary:** `Alice-Avatar-Diagnostic.log` is append-only and its
  existing historical rows predate this field, so those older rows cannot
  prove the new output format.  A clean log per launch is the next diagnostic
  step before using the list to drive the independent attachment render pass.

## Isolated attachment-diagnostic deployment — 2026-11-23

- **Implemented:** `ALICE_AVATAR_DIAGNOSTIC_FILE=<path>` now directs both
  actor-cache and live-selection diagnostics to an explicit per-run log,
  avoiding mixed historical evidence.
- **Compiled and deployed:** `Alice.exe` SHA-256
  `653643EDAF256AF8AFF8E8105410CE38BF56CC883DF715345C4930EBD8790055`
  matches the installed executable.
- **Runtime evidence:** A fresh direct-Prussia run wrote
  `selected_actor=PrussianGCInfantry xac=gfx\\anims\\Prussian_Infantry.xac
  idle=gfx\\anims\\infantry_idle_3.xsm` to its isolated log.  The temporary
  Alice process was closed after the check.
- **Remaining evidence gap:** Resource-cache diagnostics did not emit in this
  short scenario-start window, so the clean log does not yet demonstrate the
  Zulu shadow-plus-spear list at runtime.  The source parser now preserves it;
  a dedicated attachment-render pass and its own test are still required.
- **Regression checkpoint:** The installed Victoria II XAC/XSM suite was
  rerun against the current source checkpoint and passed **13 cases / 7,239
  assertions**.

## Military visual-parity acceptance audit — 2026-11-23

| Requirement | Current evidence | Status |
| --- | --- | --- |
| Visible, intact infantry bodies | Direct France and Prussia 1836 close-zoom checks on deployed builds | Verified |
| Original XAC/XSM use | Runtime selected-actor diagnostics and installed-asset XAC/XSM tests | Verified |
| Idle, movement, and attack body poses | Direct France samples of original idle_3, moving, and attack XSM clips | Verified |
| Country-specific actor selection | France and Prussia live selections; French/British/Prussian/Russian original assets covered by tests | Partially visually verified |
| Authored diffuse materials | Installed XAC material checks; live Prussian resource diagnosis selected its authored DDS | Verified for tested actor paths |
| Regional fallbacks | Actor definitions are parsed and cached from active `avatars.gfx` | Implemented; not visually sampled for every region |
| Independent attachments/equipment | Parser preserves every `attach` block | **Not rendered; incomplete** |
| Full original visual parity | Attachment render pass and broader country visual sampling remain | **Not complete** |

The explicit next implementation task is an attachment-actor resource cache and
draw pass that evaluates the referenced attachment node's current palette
transform, then renders the attachment XAC using its authored scale/material.

## Autonomous objective cutoff checkpoint — 2026-11-23 08:00 ET

The requested autonomous work window ended at 08:00 Eastern.  The deployed
body-animation and country-actor improvements remain verified as listed above.
The objective is deliberately **not** marked complete: independent attachment
actor rendering and full per-region visual sampling still require a subsequent
implemented, built, deployed, and visually verified milestone.

## Attachment renderer shadow-pass correction — 2026-11-23

- **Cause:** The first attachment-renderer integration resolved a skinned
  infantry actor for every infantry `render_regiment` invocation.  The legacy
  mesh-17 shadow pass is also an infantry invocation, so it rendered the full
  skinned body once as part of the shadow pass and a second time in the normal
  mesh-11 model pass.  This was a draw-pass selection error, not an XAC/XSM
  transform or quaternion conclusion.
- **Implemented:** `src/map/map.cpp` now selects an actor resource only in
  the normal infantry model pass (mesh 11).  Mesh 17 remains the established
  static `Infantry_shadowblob` pass.  The normal actor pass skips
  `InfantryShadowblob` to prevent a duplicate root shadow, while arbitrary
  non-shadow attachments (including `ZuluGCSpear@Right_Hand`) remain eligible
  for the dedicated attachment draw path.
- **Compiled:** `Alice.exe` and `tests_project.exe` rebuilt successfully.
- **Tested:** The installed-data XAC/XSM suite was run with
  `ALICE_TEST_VIC2_ROOT=D:\\SteamLibrary\\steamapps\\common\\Victoria 2` and
  passed **13 cases / 7,239 assertions**.
- **Deployed:** The previous installation executable was preserved as
  `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe.before-shadow-pass-fix-20261123-113235.bak`.
  The current installed `Alice.exe` SHA-256 is
  `4749DBC466A6646F7FBCBEC56380FEE26038B8E10D86FB4819C290BE282439DA`,
  verified identical to the Release build.
- **Runtime status:** The preceding build was launched directly into the
  France 1836 scenario and reached the live map from the deployed executable.
  This replacement has not yet had a fresh close-range visual confirmation;
  in particular, Zulu's authored spear still needs an in-game test before
  independent-equipment parity can be claimed.

## Attachment draw-path evidence checkpoint — 2026-11-23

- **Implemented:** Added an opt-in, once-per-pair runtime trace to the actual
  non-shadow attachment draw loop. With `ALICE_AVATAR_DIAGNOSTICS=1`, the
  renderer writes `attachment_draw actor=... attachment=... node=...` only
  after binding that attachment's VAO, VBO, texture, and rigid palette. This
  distinguishes a live GPU draw submission from merely parsing or caching
  `avatars.gfx`.
- **Shadow handling:** `InfantryShadowblob` remains submitted by the retained,
  known-working mesh-17 static shadow pass. Its authored `Root` declaration is
  parsed but is not submitted a second time in the mesh-11 skinned actor pass.
- **Compiled and tested:** Release `Alice.exe` and `tests_project.exe` were
  rebuilt. Against installed Victoria II assets, `[gfx][xac]` passed **13
  cases / 7,239 assertions**.
- **Deployed:** Backed up the prior installed executable as
  `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe.before-attachment-draw-trace-20261123-114915.bak`.
  Build and deployed executable SHA-256 both equal
  `BA1BCADB6D7452708701CC78331B267CD884678C053815F09CEFA61F713ADBFD`.
- **Live verification:** The exact deployed executable was launched through
  `Launch-Alice-Direct-Diagnostic.ps1 -Mode animated`; France was selected and
  the January 1, 1836 map loaded. The isolated runtime log confirms
  `FrenchGCInfantry`, `gfx\\anims\\french_infantry.xac`, and
  `infantry_idle_3.xsm`; nearby live armies also resolved European, Italian,
  and Middle-Eastern actor definitions.
- **Still required:** A live Zulu regiment must be loaded to produce the new
  `ZuluGCInfantry@ZuluGCSpear@Right_Hand` trace and visually confirm spear
  placement. Full attachment visual parity remains unverified.

## Original Zulu movement-clip and attachment-palette repair — 2026-11-23

- **Cause:** The prior XSM loader only recognized packed `CA` animation
  containers. The installed original `Zulu_Moving.xsm` instead contains
  standalone v1 `C8` skeletal-submotion chunks. Those records serialize the
  same transforms but omit the `fMaxError` float present in the packed v1
  layout, so treating them as 132-byte records consumed the node-name length
  and made the parser fail.
- **Implemented:** `parse_xsm` now accepts both original `CA` and standalone
  `C8` v1/v2 motion chunks. v1 `C8` records are read as 128-byte transform
  headers; packed `CA` records retain their 132-byte layout. No motion values,
  skeletons, or generated keyframes were substituted.
- **Attachment transform coverage:** Moved the renderer's rigid attachment
  palette construction into `emfx::compose_xsm_attachment_palette`. It
  validates the parent node, parent palette size, and finite result, then
  applies the named parent's current global transform once to the baked
  attachment actor. The map renderer uses this tested routine directly.
- **Regression test:** Added real installed-asset coverage for
  `ZuluGCInfantry`, `Zulu_Spear.xac`, `Zulu_Idle.xsm`, `Zulu_Moving.xsm`, and
  `Zulu_Attack.xsm`. It proves `avatars.gfx` names `ZuluGCSpear@Right_Hand`,
  resolves that node and actor, and checks finite rigid attachment palettes for
  each authentic state.
- **Tested:** `[gfx][xac]` against the installed Victoria II assets now passes
  **14 cases / 7,554 assertions**.
- **Deployed:** Previous executable preserved as
  `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe.before-zulu-c8-parser-20261123-121644.bak`.
  Build and deployed executable SHA-256 both equal
  `DF63AD709EA6F069321FFCB02F9378697809A3F6E3099A9BE81A6B4DA73D7806`.
- **Next executable action:** Launch this deployed build, load a Zulu regiment,
  and confirm the `ZuluGCInfantry@ZuluGCSpear@Right_Hand` renderer trace and
  visible spear placement during idle, movement, and attack. This visual check
  remains required before attachment parity can be marked complete.

## European actor verification baseline — 2026-11-23

- **Scope change:** Per user direction, European infantry actors take priority
  over further Zulu attachment investigation. The live Zulu selection attempt
  was stopped before loading a scenario; it produced no visual-pass claim.
- **Verified source definitions:** The installed `interface/avatars.gfx`
  resolves `FrenchGCInfantry`, `PrussianGCInfantry`, `BritishGCInfantry`, and
  `RussianGCInfantry` to their own authored XAC files. Each uses the shipped
  `infantry_idle_3.xsm`, `infantry_moving.xsm`, and `infantry_attack.xsm`
  clips and declares `InfantryShadowblob` at `Root`.
- **Implemented regression coverage:** Added a real-installed-asset test for
  all four concrete European actors. For every actor, it checks its XAC parses,
  its bind palette is identity in the baked bind-vertex convention, each of
  the three original clips parses, each has matching skeleton tracks, and the
  sampled midpoint skinning palette is complete and finite. This protects the
  actual country-specific European assets rather than only
  `generic_euro_infantry.xac`.
- **Compiled and tested:** Rebuilt `tests_project.exe`; the installed-asset
  `[gfx][xac]` suite passed **15 cases / 15,950 assertions** with
  `ALICE_TEST_VIC2_ROOT=D:\\SteamLibrary\\steamapps\\common\\Victoria 2`.
- **Not yet visually verified:** This is source/data and CPU-palette coverage,
  not a claim of in-game animation parity. The next live checks are France,
  Prussia, Britain, and Russia in that order, using the deployed diagnostic
  executable and actor-selection trace before changing another renderer path.

## European authored root-shadow restoration — 2026-11-23

- **Cause:** `InfantryShadowblob` was successfully parsed and cached as an
  `avatars.gfx` attachment, but the animated-infantry renderer suppressed the
  legacy mesh-17 pass *and* skipped `InfantryShadowblob` in the actor
  attachment loop. Consequently every animated European actor had no original
  root shadow at all.
- **Implemented:** The normal skinned actor pass now submits the authored
  `InfantryShadowblob` XAC through the same tested root-attachment palette
  path. Mesh 17 remains suppressed for animated infantry, so this restores the
  original shadow without reintroducing the duplicate legacy infantry body.
- **Regression protection:** Extended the concrete French, Prussian, British,
  and Russian installed-asset test to parse the real
  `Infantry_shadowblob.xac`, verify each actor's authored
  `InfantryShadowblob@Root` definition, and validate finite attachment
  palettes at the midpoint of idle, move, and attack clips.
- **Compiled and tested:** Rebuilt `Alice.exe` and `tests_project.exe`; the
  installed-asset `[gfx][xac]` suite passed **15 cases / 16,566 assertions**.
- **Deployed:** Backed up the previous install as
  `D:\\SteamLibrary\\steamapps\\common\\Victoria 2\\Alice.exe.before-european-root-shadow-20261123-123939.bak`.
  The Release build and installed `Alice.exe` SHA-256 both equal
  `17171F17D123CCA435D5491118E7A919F88DCEB386C5E74F750B8A58F73895FB`.
- **Runtime status:** The deployed build was launched directly with avatar
  diagnostics. The process is live and has cached original avatar resources.
  Native UI capture could not attach to this launch (foreground window did not
  expose a process id), so France/Prussia/Britain/Russia visuals and live
  attachment-draw trace remain explicitly **unverified**, not inferred from
  the successful build or cache diagnostic.


## Country infantry visible, animated and equipped - 2026-11-23 (13:00-13:40)

- **Exact causes (all reproduced on the installed assets):**
  1. Country actors never cached: the `y > -0.1` ground filter ran on raw Y-up
     vertices and kept 0 triangles, so every "selected_actor" line since the
     11:54 build actually drew the static fallback. No infantry XAC contains a
     helper plane; the only low triangles are boot soles.
  2. Per-actor VAO never called `glVertexAttribBinding`, so cached actors
     collapsed to a point (invisible).
  3. Quaternions are (x,y,z,w) but the pose composer read w first: limb bones
     were 2.2-2.9 units from their vertices, now under 0.6. The clip-bind delta
     retargeting only masked this; `animated` now uses the XSM tracks directly.
  4. Vertex influence-range indices were parsed but ignored, mis-skinning
     about 98% of vertices.
  5. Actor scale was applied to vertices but not bone translations.
  6. Attachment draws left stale parent GL state; triangles were emitted 3x.
  7. Shadow mesh node scale (0.3) was applied to bind-space skinned vertices.
  8. Rifles/helmets are named by v2game.exe itself (`Gun1`, `Helmet1`,
     `Helmet2` on `GunNode`, `HelmetNode`), not by attach blocks. Falling back
     to the `Generic` actor when a culture has none is an inference.
- **Files changed:** `src/map/map.cpp`, `src/map/map.hpp`,
  `src/graphics/xac.cpp`, `src/graphics/xac.hpp`, `tests/xac_tests.cpp`.
  `finish()` (static buildings) and shaders are unchanged. Tests that asserted
  the old w-first pose result were changed to the (x,y,z,w) expectation.
- **Test:** `tests_project.exe '[gfx][xac]'` with ALICE_TEST_VIC2_ROOT set:
  17 cases / 18,435 assertions passed. Build: Release succeeded.
- **Backups (game folder):** `Alice.exe.before-shadow-geometry-filter-20261123-130225.bak`,
  `...before-skinning-fix-20261123-131615.bak`,
  `...before-vao-binding-fix-20261123-132139.bak`,
  `...before-gear-attachments-20261123-133537.bak`.
- **Build/installed SHA-256 (match):**
  `ED6D38FBEE485E3E5A7E3C5320523D80292E3B46A33554A44076B9DD441F4D78`
- **Deployment:** installed. Log: `Alice-Avatar-Diagnostic-gear.log`.
- **Visual evidence:** previous build (`77DEC6AF...`): France seen in close-up
  screenshots, intact, French material, single body, idle and walking poses;
  Britain seen only at a distance. Current build: the user reports hats and
  rifles show; no screenshot was captured.
- **Unverified:** full-size shadow in game; attachment scale (own x parent)
  and generic-gear fallback against v2game.exe; Prussia and Russia close up;
  attack clip in game; Zulu spear/shield visually.
- **Known gap:** Spanish, Generic_Arab and Generic_SA infantry use older XAC
  node (chunk 0 v3), material-layer (4) and skinning (v2) chunks that are not
  parsed, so those cultures still draw the static fallback.
## Cavalry and artillery actors - 2026-11-23 (13:40-14:00)

- **Cause:** only the Infantry sprite resolved country actors, and only
  `avatars.gfx` was read. Cavalry riders are in `avatars_cavalry.gfx`;
  artillery actors are in the sprite pack files.
- **Original rules, read from v2game.exe (0x5ca345-0x5caa7a) and units/*.txt:**
  `<culture><sprite>`, else `<culture>Infantry`, else `GenericInfantry`;
  riders sit on `GenericMount@Saddle_Node`; gear only for Infantry/Cavalry,
  with a `Generic` fallback (replaces the earlier inference). My reading of the
  same code is that mounted troops get a Gun1 only for ZuluGC.
- **Original assets:** no cannon model was found. 19th-century artillery actors
  exist only for Prussia, the US and the CSA: a soldier plus a cannon emblem on
  a second material. Other cultures resolve to their infantry. Interwar
  `Artillery3` actors are not selected.
- **Files changed:** `src/map/map.cpp`, `src/map/map.hpp`, `tests/xac_tests.cpp`.
- **Test:** `[gfx][xac]` 19 cases / 18,476 assertions passed. Release built.
- **Backup:** `Alice.exe.before-cavalry-artillery-20261123-135338.bak`
- **Build/installed SHA-256 (match):**
  `7DCDFA240DEF7EFE8969AE562F75D63B9D2CF213FD004E0676C54EA81B731327`
- **Evidence:** 109 actors cached with national textures; cavalry pose checked
  in an offline render. Log: `Alice-Avatar-Diagnostic-cavalry.log`.
- **Unverified:** anything in this build on screen; comparison with v2game.exe.
- **Decisions:** `avatars.gfx` wins over sprite packs redefining the same name.
  Engineers, tanks and planes are not handled specially. Culture actors that
  cannot be parsed (Spanish, Generic_Arab, Generic_SA) still draw static.

## Interwar artillery fallback - 2026-11-23

- **Change (user decision):** a culture without its own `Artillery` actor now uses
  its `Artillery3` interwar actor before its infantry. This departs from
  v2game.exe on purpose. File: `src/map/map.cpp`.
- **Test:** `[gfx][xac]` 19 cases / 18,476 assertions passed. Release built.
- **Backup:** `Alice.exe.before-interwar-artillery-20261123-135744.bak`
- **Build/installed SHA-256 (match):** `0A0FF2D57FC70D479522E4124E98C90E7A0720029B88E25C1FD92F9296D84590`
- **Evidence:** load log `Alice-Avatar-Diagnostic-interwar.log`. Not seen on screen.

## One unit model per province, horse texture - 2026-11-23

- **Change (user request):** each province draws only the unit type with the most
  regiments (ties: infantry, cavalry, artillery), at the province centre.
- **Horse texture cause:** Horse.xac U coordinates are -0.98..0 but actor
  textures were loaded with clamping. They now repeat.
- **File:** `src/map/map.cpp`. **Test:** `[gfx][xac]` 19 cases / 18,476
  assertions passed. Release built.
- **Backup:** `Alice.exe.before-one-model-20261123-140023.bak`
- **Build/installed SHA-256 (match):** `795ED2A151990D006D84443E63CDBB1BF9A45A6A50318173260A8E908F442F6E`
- **Evidence:** the user's screenshot of an earlier build shows the French rider
  seated on the horse and the full-size shadow. This build not seen on screen.

## Two models for battles and separate armies - 2026-11-23

- **Change (user request):** a battle shows one model per side, facing each other;
  otherwise two or more armies in a province show the two largest, side by side.
  One army still shows one model.
- **File:** `src/map/map.cpp`. **Test:** `[gfx][xac]` 19 cases / 18,476
  assertions passed (they do not cover this selection logic). Release built.
- **Backup:** `Alice.exe.before-two-models-20261123-140433.bak`
- **Build/installed SHA-256 (match):** `841415EC62D5C396E239A914C09AADC56CF5BB257361EE694B21FF7D01892609`
- **Evidence:** none on screen yet.

## Building, ship and flag audit and fixes - 2026-11-23 (14:05-14:30)

Findings (A = fixed, B = open):

- A1 Ground shadows were drawn with the building texture (the tan port boxes):
  the static importer binds one texture per model; ports, forts, factories,
  stations, houses and ships use 2-4 materials (shadow, smoke, hull).
- A2 Fleets were all forced to one man-of-war mesh because other hulls took the
  shadow or smoke texture. Each fleet now uses its own class from ships.gfx.
- A3 Scales were hand-written and wrong: e.g. train station 1.0 (authored 0.3),
  naval bases 1.0 (0.75/0.9), blockade 1.5 (0.75), man-of-war 0.8 (2.4).
- A4 The ground-plane filter removed authored geometry along with the shadows.
- A5 Houses were drawn twice at one spot with different rotations.
- A6 Naval bases without a port target were drawn at the map origin, and the
  canal bounds check used && instead of ||.
- A7 Ship idle/move/attack clips were never played.
- A8 Floating flags were disabled for lack of a national texture.
- B1 positions.txt placement and rotation are unused: original province ids are
  not kept at runtime. Ports still sit at the middle of the coast border.
- B2 Geometry below ground level is flattened onto the surface (no water depth).
- B3 Factory smoke clip has zero duration; factories are static.
- B4 Capitals, railroads, construction sites and ship wakes are not drawn.
- B5 One ship per sea province; no two-sided naval battle display.

Also: riders carry rifles (user request; departs from my reading of v2game.exe);
flag poles beside land units and floating flags on fleets. units/*.txt marks
cavalry as floating_flag; poles for all land units follow the user's request.

- **Files:** `src/map/map.cpp`, `src/map/map.hpp`.
- **Test:** `[gfx][xac]` 19 cases / 18,476 assertions passed (no coverage of
  placement or draw selection). Release built.
- **Backups:** `Alice.exe.before-buildings-ships-20261123-141921.bak`,
  `Alice.exe.before-flag-poles-20261123-142714.bak`
- **Build/installed SHA-256 (match):** `4AD810343ADA2871305815D2E2841BC2ABAF831996B9977CCFFEBF3603DA9011`
- **Evidence:** offline textured renders; load log shows every building and ship
  actor with its own texture and scale. Not seen on screen; not compared with v2game.

## Original building positions and rotations - 2026-11-23

- **Cause:** positions.txt was unused and ports were turned 90 degrees from the
  authored convention. Original ids come from the PROV<id> province names, so
  scenarios and saves are unchanged.
- **Calibration:** 2,593 of 2,594 authored unit points lie in their own province;
  over 933 ports the landward side (+X) follows -rotation, concentration 0.95.
- **Change:** ports, blockades, forts, stations and factories use authored
  positions; ports, forts and stations use authored rotations, 0 if none (an
  assumption for forts, stations and factories). Missing data falls back to the
  computed place. Placement is ignored unless 80% of unit points match the map.
- **Not changed:** units, counters and docked fleets; houses stay on their grid.
- **Files:** `src/map/map.cpp`, `src/map/map.hpp`. **Test:** `[gfx][xac]` 19 cases /
  18,476 assertions passed (no placement coverage). Release built.
- **Backup:** `Alice.exe.before-positions-20261123-143556.bak`
- **Build/installed SHA-256 (match):** `6C133BFEA6115E95AB179C2F8B037FB499D587325EF5C0C6E41A4200231DEABA`
- **Evidence:** runtime log: building_positions offset=388 inside=2594 of=2594. Not seen on screen.

## Flags, poles and mirrored actors - 2026-11-23

- **Evidence:** user screenshots of Alice and base Victoria II at Paris.
- **Causes:** (1) XAC data is left-handed, so all actors were drawn mirrored; the
  conversion now flips Y only and draws clockwise front faces. (2) Flags were seen
  from behind: cloth culled, pole open on that side. (3) flag.xac and
  floating_flag.xac do not inherit bone scale (fit 0.00/0.02 vs 0.91/0.72); Horse.xac
  does (0.33 vs 3.97). Detected per model. (4) The pole had an extra offset and
  idle units faced east; base units face the viewer.
- **Corrects earlier entry:** the port facing formula changed with the mirroring;
  the authored +X = -rotation calibration itself stands.
- **Files:** `src/graphics/xac.cpp`, `xac.hpp`, `src/map/map.cpp`, `tests/xac_tests.cpp`.
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed. Release built.
- **Backup:** `Alice.exe.before-flag-mirror-fix-20261123-144540.bak`
- **Build/installed SHA-256 (match):** `857045C42669A3E2BCA45D7B33D46D707ED45E313107441B0E8B20982B406053`
- **Unverified:** not seen on screen. The camera tilt differs from base Victoria II.

## Map troop counters - 2026-11-23

- **Change (user request):** army counters on the map show whole thousands with K
  (nearest thousand, minimum 1K). File: `src/gui/gui_map_icons.hpp`.
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed (does not cover the GUI).
- **Backup:** `Alice.exe.before-troop-count-20261123-145135.bak`. **Build/installed SHA-256 (match):** `16A6D5F5C62BAF3293BAE4838AD13A4E8451590A803D9CE3E6282A35563C3E90`.
- **Evidence:** not seen on screen.

## Flag cloth fold shading - 2026-11-23

- **Change (user request, base-game crop):** flag cloth is lit from the pole side using
  its skinned normals (n.x swings about +-0.55 in the original clips). Other
  models are unshaded as before.
- **Files:** `src/map/map.cpp`, `assets/shaders/glsl/model3d_skinned_v.glsl`, new
  `model3d_skinned_f.glsl` (both deployed, hashes match).
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed (no shader coverage).
- **Backups:** `Alice.exe.before-flag-shading-20261123-145524.bak`, `model3d_skinned_v.glsl.before-flag-shading-20261123-145524.bak`
- **Build/installed SHA-256 (match):** `9A2B4BD3BDEFE37F2DA7FC3F42CA24EF31BAE5BA3C8C3984C764BD674B399E05`. **Evidence:** not seen on screen.

## Capital marker and flag folds - 2026-11-23

- **Capital marker cause:** an 18 px screen-space icon drawn over counters, created
  from the `alice_event_odds` element, whose sprite (GFX_alice_odds) had been
  repointed at capital_marker.png. That also replaced the event odds icon.
- **Fix:** removed the icon, restored `odds_icon.dds`, and draw the original
  `capital` billboard (building_capital.dds) on the ground under all models, at the
  authored `city` point or else the province centre. Its 5-unit width is estimated
  from a base-game screenshot (authored billboard scale 2.5). Scenarios may have the
  wrong icon baked in and need recreating for the event odds icon.
- **Flag cause:** one tilt lit the whole cloth and clipped to full brightness. It now
  uses the material's own normal map (flag_normal01).
- **Files:** `src/map/map.cpp`, `map.hpp`, `src/gui/gui_map_icons.hpp`,
  `src/gamestate/system_state.cpp`, `assets/alice.gfx`, `assets/alice.gui`, the two
  skinned shaders. Deployed copies match.
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed. Release built.
- **Backups:** `Alice.exe.before-capital-20261123-150456.bak` and `*.before-capital-20261123-150456.bak` beside each asset.
- **Build/installed SHA-256 (match):** `F20A085332F444A1FE0DA29D5538B727DDBDE598CB30571AF286D0C6C6442BD3`. **Evidence:** not seen on screen.

## Country labels rebuilt - 2026-11-23

- **Removed:** the grid/cluster regression labels, the sea-jumping region graph and the
  overlord merging (labels now follow direct ownership).
- **New:** per contiguous landmass, a stiff quadratic through the land along its principal
  axis (biased to vertical for round countries), capitals spread over 70% of the run,
  size limits fitted to a base-game screenshot of 1836 Europe. Too-small names are
  dropped; exclaves on the capital's continent need 60% of its landmass.
- **Font:** original mapfont_56 with kerning; names it cannot show use Alice's font.
- **Evidence:** offline prototype (country-label-prototype.png, earlier constants). The
  layout algorithm of v2game.exe was not decompiled: this is a fit, not a copy. Known
  misses: Ottoman Balkans angle, Wallachia/Moldavia labelled.
- **Files:** `src/map/map_state.cpp`, `map.cpp`, `map.hpp`, `text_line_f.glsl`.
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed (no label coverage).
- **Backups:** `Alice.exe.before-labels-20261123-151705.bak`, `text_line_f.glsl.before-labels-20261123-151705.bak`.
- **Build/installed SHA-256 (match):** `618EDD77046884F6FB03FD2D65699ECF3B36BB1EC0D3080C65ED0A45CCB79981`. Not seen on screen.

## Moving flag folds - 2026-11-23

- **Cause:** the fold map was fixed to the cloth while the cloth waved through it.
- **Change:** measured wave (period 3.33 s, pole to free end, amplitude about 0.18 to 0.4);
  the fold map now travels with it, widened and stronger away from the pole, and the
  cloth's own tilt gives more of the shading. Shaders only (both deployed, match).
- **Backups:** `*.before-moving-folds-20261123-151857.bak` beside the shaders. Not seen on screen.

## Country names hide when zoomed in - 2026-11-23

- **Change (user request):** names fade in the second half of the political-to-terrain
  cross-fade and are not drawn after it. Files: `src/map/map.cpp`, `text_line_f.glsl`.
- **Test:** `[gfx][xac]` 20 cases / 20,724 assertions passed; shaders compile and link.
- **Backups:** `Alice.exe.before-label-fade-20261123-152102.bak`, `text_line_f.glsl.before-label-fade-20261123-152102.bak`.
- **Build/installed SHA-256 (match):** `04A2A8C3AB18D242F694FEDF6F3531DB35290E66D913B1FA1F8B8C328A7EDC33`. Not seen on screen.

## Events without options / wrong options - 2026-11-23

- **Cause:** max_event_options went from 8 to 16 (Nov 13, 19:50) without a new scenario
  version. 025D7FA6-0.bin has the 8-option layout: the second half of every event
  table reads no options and the first half reads two other events' options each,
  so wrong effects ran. tests_scenario.bin (Nov 22) has the right layout.
- **Fix:** scenario_file_version 132 -> 133 (+save version) with a static_assert on the
  layout; launcher rebuilt to match. Existing scenarios must be recreated. No scenario
  or save was deleted.
- **Test:** `[gfx][xac]` and `[events]` passed. Probe tests were removed again.
- **Backups:** `Alice.exe` / `launch_alice.exe` `.before-scenario-version-20261123-155202.bak`
- **Installed SHA-256 (match):** Alice `0BC381D0FAFE51DC962ED7DE186089F4AA988ED80CA8F1D43E83CAE248F1A33A`; launcher `D8C53183A0514E15CAC15175DB7B9049E22CC6F9A319D835D0BB60354F150A0A`.
- **Unverified:** recreating a scenario in the new launcher and an event in game.

## Great power number centered - 2026-11-23

- **Cause:** text box is 1 px left of the 28 px badge's center; height depends on the font.
- **Change:** the digits' visible bounds are centered on the badge in the top bar,
  diplomacy window and nation picker. Files: `src/gui/gui_common_elements.hpp`,
  `gui_topbar.hpp`, `gui_nation_picker.hpp`, `gui_diplomacy_window.hpp`.
- **Test:** `[gfx][xac]`, `[events]` passed (no GUI coverage). **Backup:** `Alice.exe.before-rank-center-20261123-155524.bak`
- **Build/installed SHA-256 (match):** `B9C7A4CCF3F1CF32A138F11F796F0C2984056C6BE57E59B4FF22F3AD9CB536B4`. Not seen on screen.

## Launcher title - 2026-11-23

- Heading and window title now read `Launcher` (user request). File: `src/launcher/launcher_main.cpp`.
  The `Project Alice` save folder path is unchanged. Backup: `launch_alice.exe.before-title-20261123-161900.bak`.
  Launcher SHA-256 (match): `4137B8D741E05565112DE8F370B8130488C02C444416748CC41485D59C763A8A`. Not seen on screen.

- Follow-up: shared error dialog titles now say `The game`. Alice.exe `60443292A7D95E4DA1629F6C11DD183AF2E0BBD2E749B58A39EFB69C6C47C0F1`, launcher `16C60654E51D30C29E9CEA45542E622B8C71610D5213043B6FB79BAA5AB427B8`; backups `.before-error-titles-20261123-162324.bak`.

- Follow-up: portrait cleared from `assets/launcher_bg.png` (deployed copy matches; backup `launcher_bg.png.before-portrait-20261123-162954.bak`). Program icon unchanged.

- Follow-up: launcher heading, window title and file description are `VIC 2 Launcher`; file name unchanged. New `src/launcher/launcher_version.rc`. Backup `launch_alice.exe.before-vic2-title-20261123-163250.bak`. Launcher `4FFAA32D1EC8AD52AC66C1A45A45B9E798024A10204CD84C65DCD63EB8E97601` (match).

## Mod compatibility, GFM pass 1 - 2026-11-23

- **Causes:** one unreadable statement discarded a whole event option; effects over 64K cells were dropped; armies of
  nations without land (e.g. BOR) and rebel armies were given to the province owner; `military_reform = ...` unsupported in
  country history; effect tooltip table lacked `x_war_countries_scope` (read past its end) and had terrain entries swapped.
- **Change:** options keep their readable statements after a structural bytecode check; oversized scopes are divided into stored
  effects run by the new `call_stored_effect` opcode; those oob files are skipped with a warning; a regiment whose home has no
  owner is removed; reform keys accepted; tooltip table fixed, both tables size-checked at compile time.
  `scenario_file_version` is now 134 + save version.
- **Files:** `src/scripting/script_constants.hpp`, `effects.cpp`, `src/gui/gui_effect_tooltips.cpp`, `src/parsing/effect_parsing.*`,
  `nations_parsing.cpp`, `parsers_declarations.cpp`, `src/gamestate/system_state.cpp`, `serialization.hpp`, `tests/determinism_tests.cpp`.
- **GFM load, before -> after:** 22 -> 20 errors (the rest are mistakes in the mod's files); options without effect 456 -> 451;
  foreign-home warnings 210 -> 49; regiments 1962 -> 1809; armies 755 -> 550; 12,783 effects, 0 malformed. Vanilla: 0 errors.
- **Test:** `[gfx][xac],[events]` 20,745 assertions / 22 cases, including a new `[oversized-effect]` test; 60-day tick test passed
  on GFM and on vanilla (through the same harness). `sim_week` segfaults before loading data; cause not confirmed
  (it uses its own scenario fixture), and not compared with the previous build.
- **Backups:** `Alice.exe` / `launch_alice.exe` `.before-gfm-compat-20261123-170645.bak`
- **Build/installed SHA-256 (match):** Alice `5B0651CF1B15B68145E040C78617B9AD551315631AD1F86C3A78A0C93CD7D55B`; launcher
  `38A813ED5986B108815C9E2EB35543B676C87E4FEED39A322605D54FDABD631E`.
- **Visual evidence:** none. **Unverified:** a new GFM scenario in the launcher, the affected events and tooltips in game, long games,
  other mods, remaining warnings (49 foreign-home regiments still move to the province owner). Not built: `save_editor`, `dbg_alice`
  fail on warnings treated as errors.

## GFM typo repairs - 2026-11-23

- **Cause:** mistakes in GFM's scripts. **Change:** `src/parsing/script_repairs.hpp` corrects exact known texts in memory for cb_types,
  decisions and events; mod files are not written; each use is listed as a `repaired` warning. Hooks: `src/gamestate/system_state.cpp`,
  `src/parsing/parsers_declarations.hpp`.
- **Result:** GFM errors 20 -> 3. Left as reported: tag IQC and culture qajar (nothing matching exists), `state_scope` inside a nation
  scope (its content contradicts itself). Judgement: `mobilize_tribesmen` read as `rally_tribesmen`.
- **Test:** `[gfx][xac],[events]` 20,745 assertions; 60-day tick on GFM and vanilla passed; vanilla has 0 errors and 0 repairs.
- **Backups:** `Alice.exe` / `launch_alice.exe` `.before-gfm-repairs-20261123-180432.bak`
- **Build/installed SHA-256 (match):** Alice `69211B1681724B694AED70F7840A2C12CB265929009B800A0650D501EF076C8D`; launcher
  `696FDD6BB70C59BD1DA5D0F195EE18AB0030438102A57A43CCDD3A553D51F702`.
- **Visual evidence:** none. **Unverified:** the repaired decisions and events in game; a scenario made by the launcher.

## GFM crash after starting the clock - 2026-11-23

- **Cause (by controlled reproduction):** heap corruption on this AMD OpenGL driver when event windows load DXT textures whose size is
  not a multiple of 4 (GFM has 6,067, the base game 2). Keeping pixel data used `glGetTextureImage` on them. The exact faulting
  instruction is inside the driver and was not isolated between upload and readback; both no longer use it for these files.
- **Change:** software DXT1/3/5 decoder; textures of such sizes are uploaded as RGBA8, kept pixel data for any DXT file comes from
  the decoder. Also: an arrow draw call used another list's length. Files: `src/graphics/texture.cpp`, `texture.hpp`, `src/map/map.cpp`.
- **GFM errors 3 -> 0:** the last three conditions (tag IQC, culture qajar, state test on a country) are removed in memory, which
  matches what the loader already did. File: `src/parsing/script_repairs.hpp`.
- **Test:** windowed runs, same harness. Before: GFM crashed in every run from the ordinary build (vanilla 3/3 survived). After: 4/4 nations
  for 60 s, 200 s observer at speed 5 from the 1836 bookmark, 120 s from 1830, vanilla 90 s. `[gfx][xac],[events]` 20,745 assertions,
  60-day GFM tick passed. Temporary diagnostic code was removed before the deployed build.
- **Backups:** `Alice.exe` / `launch_alice.exe` `.before-gfm-crash-20261123-192614.bak`
- **Build/installed SHA-256 (match):** Alice `43E52904D847D6D9DF96A904E4C7E0BD6E07FCEE7B7F8D13C460DB9DA4EF66DE`; launcher `77FF9EF746BB24D1CEC7A10AE34ECB3EC8B5BF103E3CAE89C69D779A334C8E4A`.
- **Visual evidence:** none; picture appearance in GFM event windows not looked at.

## Reform title position - 2026-11-23

- **Cause:** every reform title was raised 7 px, which suits wrapped titles in the base layout; GFM positions its titles itself.
- **Change:** only wrapped titles in boxes too short for two lines are raised. File: `gui_reforms_window.hpp` (politics subwindows).
- **Test:** `[gfx][xac],[events]` 20,745 assertions passed (no GUI coverage). **Backup:** `Alice.exe.before-reform-titles-20261123-193731.bak`
- **Build/installed SHA-256 (match):** `DE85ED1B8037863821F0D8EAACAA926A8A2545A4790A780FE2023BBC852FA3A3`. Not seen on screen, in GFM or vanilla.

## Spanish, Arab, South American and African actors - 2026-11-23

- **Cause:** their XAC files use older chunks (node v3, material v1 + layer v2, skinning v2) that the parser rejected.
- **Change:** those chunks are read; a soldier's unskinned leftover rifle/headgear (Generic_Arab_Infantry, Generic_Euro_Infantry2) is not
  drawn, as the same items are attached to GunNode/HelmetNode. Files: `src/graphics/xac.cpp`, `xac.hpp`, `src/map/map.cpp`, `tests/xac_tests.cpp`.
- **Test:** all 232 shipped XAC files parse without errors (one-off scan); `[gfx][xac],[events]` passed, with the four families added to the
  asset, bone placement and clip tests. **Visual evidence:** offline render `older-unit-actors.png` (France for comparison).
- **Backup:** `Alice.exe.before-older-actors-20261123-200436.bak`. **Build/installed SHA-256 (match):** `9295ACB887267C6C3414E86B72F1C72637D73E454D1B4F343B70EEE11A617504`.
- **Unverified:** in game appearance. Whether the original draws the leftover props was not checked.

## tdebug tooltips - 2026-11-23

- **Change:** console command `tdebug` toggles debug lines on map tooltips (all map modes and zooms), unit, decision, event and country name
  tooltips. File ids come from definition.csv, provinces.bmp and region.txt, so renamed provinces keep their number and no scenario change is
  needed. Files: `src/gui/tdebug.hpp` (new), `map_tooltip.cpp`, `unit_tooltip.cpp`, `gui_topbar.hpp`, `gui_event.cpp`,
  `gui_decision_window.hpp`, `src/gamestate/commands.cpp`, `system_state.cpp`.
- **Test:** one-off check of recovered ids and region keys against the scenario's own: vanilla 3,248/3,248, GFM 4,000/4,000.
  `[gfx][xac],[events]` 31,965 assertions passed.
- **Backup:** `Alice.exe.before-tdebug-20261123-201919.bak`. **Build/installed SHA-256 (match):** `9246790A7E456DD93421EFF4492EBCEE9929D3915199BD7F7A6990C97FF50A74`.
- **Unverified:** the tooltips on screen. Script ids of triggered and province events are not stored in scenarios, so only their title key shows.

## Script ids for all events - 2026-11-23

- **Change:** triggered and province events now store `legacy_id` too; tdebug shows it; `fire-event` also finds triggered country events.
  `scenario_file_version` is 135 + save version (recreate scenarios). Files: `dcon_generated.txt`, `nations_parsing.cpp`, `serialization.hpp`,
  `gui_event.cpp`, `gui_console.cpp`, `tests/determinism_tests.cpp` (counts in the GFM report).
- **Test:** GFM and vanilla load with 0 errors; 60-day tick on both; `[gfx][xac],[events]` passed.
- **Backups:** `.before-event-ids-20261123-203005.bak`. **Installed SHA-256 (match):** Alice `579226DBFFEBF03A2D1D11FF04CA066861D5142AC70988AE84A2EA3571FE22F4`; launcher `9301BA9BAC2AE1BF85F6A8B815376F7CD96F8A9429185D09C36231FB9E9A137A`.
- **Unverified:** on screen; `fire-event` in game.

## Artillery shown as infantry with the emblem - 2026-11-23

- **Change (user request):** artillery draws the culture's infantry actor (gear, shadow, infantry clips) plus only the ring and cannon of an artillery
  actor, with that actor's idle clip. Cultures without an artillery actor use the Prussian bronze emblem. Files: `src/map/map.cpp`, `map.hpp`.
- **Test:** `[gfx][xac],[events]` passed (no coverage of model choice). **Visual evidence:** offline render `artillery-infantry-emblem.png`.
- **Backup:** `Alice.exe.before-artillery-infantry-20261123-204444.bak`. **Build/installed SHA-256 (match):** `688AF9B1B8827763C31EFC96CD4E0178476EF826E4AC7907FF51F0747F501174`. Not seen in game.

## GFM zoomed-in map brightness - 2026-11-23

- **Cause:** GFM's `colormap.dds` is BC7 with a DX10 header, which the loader rejected, so a third of the land color was black. GFM's
  `texturesheet.dds` was also ignored for the base game's tga, and could not have been read.
- **Change:** DX10 headers for BC1/2/3/7 are read (BC7 uploaded as BPTC); a dds terrain sheet is preferred and decoded in software.
  Files: `src/graphics/texture.cpp`, `texture.hpp`, `opengl_wrapper.cpp`, `src/map/map.cpp`.
- **Visual evidence:** frames captured from the game at the same place and zoom: `gfm-map-brightness.png` (GFM before, GFM after, vanilla). Center
  average RGB 56,66,91 -> 95,105,131. The capture hook was removed before the deployed build. `[gfx][xac],[events]` passed.
- **Backup:** `Alice.exe.before-gfm-map-20261123-210125.bak`. **Build/installed SHA-256 (match):** `9B860CC150CCC0CDCE2351FBF0D6DEED200C484F009A32A22BE65E94B1F68028`.
- **Unverified:** terrain map mode, other mods, other regions.

## Dedicated server, multiplayer menu and Docker files (2026-11-23)

- **Dedicated server:** `Alice.exe <scenario> -server [-port -password -control -save -autosave -log]`. Needs no game files, LLVM-C.dll or icu.dll (now delay-loaded; fonts skipped when headless). Shared speed/pause, waits for the slowest player, returns a player to their country, repairs desyncs, pauses and saves when empty.
- **Causes of drift after joining, found by comparing every stored field of server and joiner:** values saved nowhere but carried from day to day (now sent as a snapshot with each synchronisation); nation purchase order kept outside the container (rebuilt from ranks); the element of the invalid id accumulating population of unowned land and prestige of missing leaders (guarded at source in `demographics.cpp` and `military.cpp`, and cleared at every synchronisation by `null_slots.cpp`). The two guards also apply in single player.
- **Menu:** the original `multiplayer_menu` panel: name, address, password, Join server, Host, Back (`gui_startup_multiplayer.cpp`). It asks the server for its scenario, picks the matching local file, and starts Alice again with it. Leaving a multiplayer game no longer stops it for everyone. Launcher Join/Host start `Alice.exe` instead of the missing `AliceSSE.exe`. Player names up to 47 characters. Protocol version 2.
- **Docker:** `docker/` (Dockerfile with Wine, compose, entrypoint, alice-ctl, prepare.ps1, README).
- **Files:** `src/network/*`, `gamestate/commands.*`, `gamestate/system_state.cpp`, `entry_point_win.cpp`, `window/window_win.cpp`, `filesystem/simple_fs_win.cpp` (ALICE_DATA_DIR), `text/fonts.cpp`, `economy/demographics.cpp`, `military/military.cpp`, `gui/gui_nation_picker.hpp`, `gui_topbar.hpp`, `gui_chat_window.hpp`, `gui_main_menu.hpp`, `launcher_main.cpp`, `CMakeLists.txt`.
- **Tests (local, real processes):** three clients on vanilla and GFM, all 24 checks, server in an empty folder; every field compared for 129 days after a late join (GFM); stop, restart from save and rejoin on both; menu join with a different scenario open. Unit tests 31,965 assertions / 22 cases pass.
- **Visual evidence:** `multiplayer-menu.png`, `multiplayer-lobby.png`.
- **Backups:** `Alice.exe.before-multiplayer-20261123-224452.bak`, `launch_alice.exe.before-multiplayer-20261123-224452.bak`.
- **SHA-256 (build = installed):** Alice.exe `54A64660A013E92D4F8E61D8E9DB3051B013814FB7F3CCEBE6FE37CBBCF9DCDC`; launch_alice.exe `9B6D6AD88322441040A6D525C762AD99E6DDD3A47A9EBA3C1413576B66FA171C`.
- **Not verified:** the container (no Docker here), Wine giving results identical to Windows, play over a real network or the Cloudflare tunnel, two different computers/CPUs, typing into the menu by hand, a full-length campaign.

## Website, login, downloads and encrypted connection (2026-11-23)

- `docker/online`: Rust workspace. `alice-gateway` (website, Cloudflare Access signature check, zstd file batches, websocket relay to the game, owner functions); `alice_connect.exe` (browser login, downloads with SHA-256 checks and backups, relay; `publish` for the owner). Alice's menu starts it for web addresses (`gui_startup_multiplayer.cpp`).
- `docker`: image now builds the gateway; entrypoint supervises website and game, picks the newest save matching the scenario; `publish.ps1` replaces `prepare.ps1`.
- Tests: 7 Rust unit tests; end to end with the real entrypoint (Wine replaced by a stub), GFM upload (24,402 files), download to an empty folder (24,101 mod files identical), Alice update with refusal and backup, two players identical after play, repair of a changed file, scenario switch and return to the save, menu join; with a stand-in for Cloudflare: login, forged login, wrong state, non-owner, path traversal, foreign websites refused. 24 multiplayer checks and 31,965 unit assertions pass.
- SHA-256: 
  - Alice.exe `6378C08DE9A1D6DEAF868C1EC79B01C45B0DFF59DF6BFED6E2EF0CCBF9E4A430` (build = installed: True) backup: Alice.exe.before-online-20261123-232326.bak
  - launch_alice.exe `7B474D78281A0BAF22B222D721426C76B6A7715BBE1B8ACAA5F3DC96F091DF16` (build = installed: True) backup: launch_alice.exe.before-online-20261123-232326.bak
  - alice_connect.exe `A4E36560E72100BC47EA698AB6D4E50BA2928DB7DAE51CAF4186E91F9B84AD52` (build = installed: True) backup: 
- Not verified: the container image itself, Wine matching Windows, the real Cloudflare service, different computers, friends' first installation by hand.

## Installed on the home server (2026-11-23)

- CasaOS app `alice-server` (image `alice-server:local`, built in `~/alice-server`; data `/DATA/AppData/alice-server`; game port 1984, website port 18084). Definition: `docker/casaos-compose.yml`.
- Test: three Windows clients over the home network against the Linux/Wine server, GFM 1830.1.1 to 1836.8.26 with a late joiner: checksums of server and clients identical, no repairs. Restart resumed the game.
- Not yet: Cloudflare hostname and login (website closed until then).
- Follow-up: manual saves on a server had null characters in their name (`serialization.cpp`). Alice.exe `F33B8AA73ABFC8985222C138EA32FC132857729D072EACEE8EB282F6A296A8E5` (build = installed = server); backup `Alice.exe.before-server-save-20261123-233928.bak`.

## Passwords instead of the Cloudflare login (2026-11-24)

- At the user's request: game password to join/download, owner password (or the home network, by number) for the panel; rate limited. Cloudflare Access code and browser login removed. All end-to-end tests repeated and passing.
- Alice.exe `B9A9536003818A92A5DA595102DA74E4DF4C9FDBBC674A8C96EEF9DE98EA629E` match=True backup Alice.exe.before-passwords-20261124-000857.bak
- alice_connect.exe `CC59B652D48791C154628891515921FFE66E498F57E5B9EB7056B377F44CC608` match=True backup alice_connect.exe.before-passwords-20261124-000857.bak

## Icon (2026-11-24)

- `src/alice.ico` replaced by the user's icon (previous: `src/alice.previous.ico`); game and launcher.
- Alice.exe `E71905C728F7B06B1A4EAA9D6D6232331D50995B06BF5B9988C72C1CA0C18165` match=True backup Alice.exe.before-icon-20261124-001342.bak
- launch_alice.exe `CBCDABB69524BE9BC3005F264B5DCF3DA81C695FDE4928B4B2D9E78C0FCB2809` match=True backup launch_alice.exe.before-icon-20261124-001342.bak

## Name while running (2026-11-24)

- Window title and Windows description `Victoria II (Rust)` (`window_win.cpp`, `game_version.rc`). Alice.exe `DDFDE3480B4C4A7259FD4812786EB950B60EC8DFAADE629D77ED042C30347B01` (build = installed = server), backup `Alice.exe.before-rename-20261124-001703.bak`.

## Saves and start dates (2026-11-24)

- Files are named by mod and date (`GFM_1835-02-24_ENG.bin`, `autosave_GFM_1835-02-24.bin`); two autosaves per mod, everywhere. A server does not autosave when the date has not moved. Files: `serialization.cpp`, `system_state.*`, `constants.hpp`, `network.*`.
- Panel: lists open downwards, readable saves of the loaded scenario only, start dates from the mod's bookmarks; choosing a start survives restarts; load works from a running game. `docker/online`, `entrypoint.sh`.
- Tests: 11 Rust tests, end to end with the real entrypoint (GFM 1830/1836, continue, load, restarts), 24 multiplayer checks, 31,965 assertions.
- Alice.exe `7FACA4CC7AE2030A248C472AE7910EFA5C9AF68C8FAA135BE523B2D038474218` match=True backup Alice.exe.before-saves-20261124-003845.bak
- launch_alice.exe `F377966B91048C832655F82D9CF419D0FA0274D007201F54DF35BCE9B443DFC2` match=True backup launch_alice.exe.before-saves-20261124-003845.bak
- alice_connect.exe `020320CFECEC4FC4305A80F0883AF0A223BFB3DDFD4A87F7C3D9303B41076C20` match=True backup alice_connect.exe.before-saves-20261124-003845.bak

## Unreachable address behind a VPN (2026-11-24)

- From a NordVPN exit the domain resolves to 172.64.80.1, which does not answer. `alice_connect` now probes the addresses (4 s), asks public directories, then other Cloudflare entrances (certificate still checked). Name field moved into its frame.
- Alice.exe `CC946A1C1C03A2FA7DE359B50D3F28B2206FBBC252C977AF38E8DB50F0113440` match=True backup Alice.exe.before-route-20261124-004635.bak
- alice_connect.exe `9CEFDDFE393451C42D9CC4DF0B3DF078B2E4D8192DD9615B279ABBB7E9238801` match=True backup alice_connect.exe.before-route-20261124-004635.bak
- Fallback entrances are proven with a page load first. alice_connect.exe `205855DE4C3B135C50834341F6A17B97865F536DA3BFAAFB28E76C473AA85BF5`.

## Pause messages, deleting saves (2026-11-24)

- Pause/resume lines leave the map view 30 s after they arrive, also while paused (`gui_chat_window.hpp`, `gui_graphics.hpp`, `commands.cpp`); they stay in the chat window. Seen: `pause-message-shown.png`, `pause-message-gone.png`.
- Panel: delete per save (owner only), heading Victoria II Server (Rust).
- Alice.exe `C8CADDF21DDFFCF18D206BE58FDDD5535D4F689498DDF06700A0F51998A16110` match=True backup Alice.exe.before-fade-20261124-010652.bak
- launch_alice.exe `5C973A8E9F5224F8AA79DCC94BCB4258C7A6B1407514882A47A8B4E871B1B0A3` match=True backup launch_alice.exe.before-fade-20261124-010652.bak

## Divergences of Darkness Fan Fork (2026-11-24)

- Report: all errors gone (GFM and vanilla also 0). Conditions about undefined things are false, as in Victoria 2, not left out (`trigger_parsing`); provinces beyond the map, undefined leader traits, second uses of an event id, activate_building/activate_unit and ai_will_do in effects are warnings; missing ruling parties fall back to the same ideology; province_id works on pops; twelve in-memory typo repairs (`script_repairs.hpp`). Rejoining follows the country after a tag change (`network.cpp`).
- Tests: 60 days twice identical (9,366 checks); AI game from 1836, last state: EXC ConnectionResetError(10054, 'An existing connection was forcibly closed by the remote host', None, 10054, None) {'server': 4294967295, 'Anna': 4294967295}; multiplayer checks. Seen: `dod-menu.png`, `dod-map.png`, `dod-close.png`.
- Alice.exe `60C6F10F70B9E36FA96D10272E6AC75CD8D3238045882654E08EC11180A774AB` match=True backup Alice.exe.before-dod-20261124-015011.bak
- launch_alice.exe `FD77BC48AB209AC3F6A6978EFD83C164F08117A75C14BF197982F4C17226147A` match=True backup launch_alice.exe.before-dod-20261124-015011.bak

- Panel: Restart server button (2026-11-24). Divergences of Darkness uploaded.

## Installer (2026-11-24)

- `docker/online/setup`: offline installer (`victoria2-setup --pack GAME OUT.exe`), finds Steam/GOG/disc installs, icons, Apps entry, uninstaller. Programs no longer need Microsoft's runtime or LLVM-C.dll. The launcher makes the base scenario on first start. Published with the client and offered by the website. Seen: `installer.png`.
- Alice.exe `EA6E50F15C2C2F0D7946DDE31C7658DAF58D43414361E4B903E7570B0CC1C816` match=True backup Alice.exe.before-setup-20261124-021915.bak
- launch_alice.exe `4207F431D51A1B0340CFE8CDB97278C539F8270B1496EAC6AB68CEE2A578579D` match=True backup launch_alice.exe.before-setup-20261124-021915.bak
- alice_connect.exe `1E02CB589C28734A3D7FC03E1B70E0059A55D6FBB31BF7198886F5A5A76F9314` match=True backup alice_connect.exe.before-setup-20261124-021915.bak

## Too many early rebels (2026-11-24) - NOT INSTALLED, waiting for the owner's own test of the present game
- **Cause:** `modifiers.cpp recreate_national_modifiers` scaled `total_occupation` by 100 x the occupied fraction; `docs/rules.md`, the single-nation update and the tooltip use the fraction. Occupied countries went straight to maximum war exhaustion, whose militancy drove their pops to rebel. Second change: `get_faction_brigades_ready` counted every member, rules.md counts only pops with MIL_TO_JOIN_RISING.
- **Evidence:** all-AI Divergences run from 1836, rebel pops before -> after: 1841 2.5M -> 0.6M, 1845 7.3M -> 1.5M, 1849 25.2M -> 5.7M, 1853 20.6M -> 9.4M, 1857 16.0M -> 9.9M; occupied provinces 1849 109 -> 4, 1857 25 -> 13. One run each; games diverge randomly. Owner's 1864-01-01 autosave: 18.9M rebels, war exhaustion +0.33 militancy/month, the largest term.
- **State:** source only. Nothing installed or published; no backup needed. Temporary measuring command removed again; `build-rust-shadow-fixed` still holds the measuring build, rebuild before any deployment.
- **Unverified:** late game, other mods, separate effect of each change, play in the real game; also affects occupied countries' prestige, imports and population growth. War exhaustion weighting by war-policy support (rules.md) is not implemented. Multiplayer: server and clients must change together.

## Economy and rebel audit against real Victoria II saves (2026-11-24) - NOT INSTALLED
- **Compared with:** owner's own v2game saves of Divergences (1836, 1842, 1849, 1856, 1864) and docs/rules.md.
- **Prices:** original 0.9-4x base (rule: limited to 1/5..5x). Alice clamps only at 0.001..100000; shortages during the 365-day presimulation launch prices: 1836 furniture 4984x, liquor 10698x, clothes 4142x. Median factory cost 790x base in 1836, 411x in owner's 1864 save.
- **Gold:** original fixed price; Alice recomputes from a labourer's needs, reaching 14285x base.
- **Poor income:** `inflation` scales all pop pay (0.12-0.32) to a fixed money total while prices are free; rgo owners get 5% plus 80% above minimum wage (min wage is 0 without reforms). Incomes 1836 poor:rich 2.2M:8.3M; original tax collected 16.7k:3.5k.
- **Expenses:** salaries are paid from needs costs; scaled 6/8/4 per 100k against the original's 0.25; SCA 1836-1840 rich/poor/salaries and treasuries in scratch tables.
- **Artisans:** profit response tuned to huge prices, inputs counted twice (`min_input` in consumption and production), base multipliers 0.85/1.05 against the original's 1/1. Silk and luxury clothes/furniture production is 0.
- **Rebel regiments:** original 0, 0, 38, 21, 22 (1836, 42, 49, 56, 64); Alice 671 in 1849, 231 in owner's 1864-01 save; with the rebel fix of the section above 23 (1849), 21 (1857). Original rebels with militancy >= 8: 0.9, 7.2, 5.6, 13.2, 15.5M; rebel-fixed run 0.6M (1841), 5.7M (1849), 9.9M (1857).
- **Prototype (`docs/economy-audit/economy-prototype.patch`, ALICE_ECO=127, ALICE_NEEDS=4.5,2.5,1.25):** prices 0.2-5x, factories 2.9x (1841), 0.5x (1849), 2.4x (1856); 1841 SCA taxes sane. NOT READY: by 1849 many treasuries run dry (SCA spending 22%), rebels rise to 24M and 218 regiments in 1856; everyday satisfaction 0.06 against 0.2. Removed from the source again. The rgo split is from memory of the original, checked only against the saves' totals.
- **State:** source holds only the two rebel changes; installed Alice, server and scenario unchanged. Server and clients must change together, and the scenario must be remade because prices are presimulated into it.

## Economy and rebels installed (2026-11-24 15:08) - supersedes the two "not installed" sections above
- **Changes:** `economy.cpp`: price = base x sqrt(demand/supply) within 1/5..5x, slow; gold price fixed; income no longer scaled; rgo owners min(2 x owners / workers, half); producers paid only for what sells; artisans choose by margin, inputs counted once, base factors 1. `defines.hpp`: needs scale 6/8/4 -> 2/1/0.5 (old scenarios converted at run time). `modifiers.cpp` total_occupation fraction. `rebels.cpp`: only angry pops count, rising size = organization (at most 20%, at least 1 regiment).
- **Tests:** unit 7,263 assertions / 59 cases, [gfx],[xac],[events] 127 / 22; all-AI Divergences 1836-56 on a fresh scenario: rebels 7.5M (1849; original 5.6M) and 9.2M (1856; 13.2M), regiments about 57 and 45 (original 38, 21). Without the rising change 24.8M and 30.9M. Prices 0.3-1.6x. GFM 1830-33 (old scenario): 0.6-1.8x. Multiplayer test identical (only fail: asks for ENG, which Divergences lacks). Download, join and checksum through the domain identical.
- **Backups:** `Alice.exe` / `launch_alice.exe` `.before-economy-20261124-150805.bak`; server saves copied to old-saves/before-economy-20261124-150805.
- **SHA-256:** Alice C16C282507112677CDD2E6CABDF2FED302A8E62FE96D51BCFAFC3698EA01F60C, launcher 144C3353CDF2981660BE961F5B27B75BA13B6A71CD7DF057BE1F4E503ADAB0C3, Setup 27547CB69C402EC4D977D7405A35B94FEB6764F18B78796451211823384833A1. Matched on this PC and the server.
- **Scenarios:** EC0D0D00-0.bin (Divergences), EC0F0F00-0.bin (GFM, active on the server, new game). Old ones kept.
- **Unverified:** on screen, after 1856, vanilla and Napoleon's Legacy; everyday needs about 0.1 against the original's 0.2; poor incomes below the original's; large countries in long wars still go broke (Scandinavia).

## Budget projection and original trade screen (2026-11-24 15:42)
- **Projection:** top bar shows the real treasury change; the estimates were wrong. Domestic investment added life and everyday needs (only luxury is paid); social spending ignored administrative efficiency; construction ignored the admin cost factor and used 0.1 instead of 0.5 for upgrades; overseas used another price. `economy.cpp`. Test: GFM 1837, countries that can pay everything: projected = actual to 0.1 (ENG -243.6, PRU 189.5, AUS 20.5, BEL 17.3). Countries out of money still differ, as they cannot pay what is projected.
- **Trade:** topbar opens the original `country_trade` instead of `alice_country_trade`; goods groups, needs lists, details, Confirm Trade (slider no longer takes effect by itself), market activity = imports and cost, common market = produced, change, exported; empty rows hidden, biggest first. `gui_trade_window.hpp`, `gui_topbar.hpp`. Need figures use the real needs scale. Not restored: automation checkbox (no stockpile automation in Alice), Buy/Sell is Fill/Use.
- **Scenarios:** launcher takes the highest number; the new ones had 0, so old ones were used. Renumbered 10-12, new vanilla EC0A0A00. `mksc2` in scratch.
- **Tests:** 7,263 assertions / 59 cases; multiplayer on GFM ALL OK; join through the domain identical. Screenshot of the trade screen (test build, GFM France 1836).
- **Backups:** `.before-trade-20261124-154228.bak`. **SHA-256:** Alice 99A9D9A77219A78E3AC2D8EFB61E9C58E7BF49E802CDEB518709CAB83FFDA362, launcher 08065E64B92122E0B916F9FCB379F145C4EC8E09E1C4CB4BB77E3E7315459981, Setup 26C403AB78470C95F8F8FF96F98857B0F814706A1477FFB3B8BA69031BD84268; same on the server.
- **Unverified:** clicking through the trade screen, Increase column over days, budget screen on screen, other mods' trade screens.

## Diplomacy: button look, alliance dialog, peace answer, AI alliances (2026-11-24 16:08)
- **Buttons:** unavailable = the original's `buttonstate.fx` luminance, no brightening under the mouse (`ui_f_shader.glsl`, `gui_element_types.cpp`; applies to all unavailable buttons and icons). Button labels drawn on whole pixels.
- **Alliance:** Form/Dissolve Alliance opens the original dialog with the country's name; for AI countries also whether it would accept, with the reasons on the info icon. The button is no longer grey because the AI would refuse.
- **Peace:** the original's line (`PEACE_WILL_ACCEPT` / `PEACE_WILL_NOT_ACCEPT`), also in crisis offers; none for players.
- **AI alliances:** relations must reach define RELATION_LIMIT_NO_ALLIANCE_OFFER + 1 and 25 more per ally it has (own choice, limit 150; subjects do not count), and no hostile/opposed opinion either way. Evidence: owner's saves have most alliances at 100+ relations (+100 on accepting) and mostly 1 ally per country. Now vanilla 1836: of 97 countries accept FRA 3, PRU 17, ENG 6, SPA 2, USA 3; 1840: 1, 12, 6, 0, 1. Alliances in the world 2 -> 36 in 1840 (original Divergences about 70 without subjects).
- **Tests:** 7,263 assertions / 59 cases; multiplayer GFM ALL OK; join through the domain identical. Screenshots of all three; agree button used in the test window (alliances made, points spent).
- **Backups:** `Alice.exe.before-diplomacy-20261124-155949.bak`, `Alice.exe.before-alliance-20261124-160821.bak`, shader `.before-diplomacy-20261124-155027.bak`, `alice.csv.before-alliance-...`.
- **SHA-256:** Alice 861897CB8A83AACC65CBB12D1B8C5663852FBB33CE004573409C20B83C97C0BA, Setup 0E265A29B657F6EBD066B1E0003726D0DFB435E67B3F1368F3F622CAD65D634C; same on the server.
- **Unverified:** the green peace line, crisis offers, other mods, long games with fewer alliances. Other diplomatic actions still act at once.

## Diplomatic points at the start (20261124-163728)
- **Cause:** countries with history files began at 0. Original: 3 civilized, 1 uncivilized (owner's 1836 and 1837 Divergences saves, countries that do not exist, rate taken out). Monthly gain is the original's (0.3 base, great powers double).
- **Fix:** `system_state.cpp`, and `serialization.cpp` for existing scenarios (applied when every value is still 0 or 1, only true at their start), so no new scenarios. Test: day 2 all 3.0, Feb 2 3.6 for great powers.
- **Backup:** Alice.exe.before-points-20261124-163728.bak. **SHA-256:** Alice 2CFD93D010A3133449A224272F1AE9BFB4027DD5AAB5A5947BA49A3782D55423. The local multiplayer test was interrupted; a join through the domain was compared instead.

## Music: Victoria 3's files, player, map modes (20261124-165554)
- **Music:** if Victoria 3 is found (same Steam library, Steam's main library or libraryfolders.vdf), its remastered Victoria 2 tracks (preorder DLC) replace the same tracks, and 8 tracks of its soundtrack are added; five songs without a remaster stay. Files are played in place; mp3s behind a large cover picture (which Windows cannot open) are played from a tagless copy in %TEMP%\Victoria II (Rust) music. `sound_win.cpp`.
- **Player:** `gui_music_player.hpp`, `assets/music_player.gui/.gfx`, own pictures `assets/music_*.png`: strip in the upper right corner (previous, pause, next, list) and a window with all tracks, lengths and volume. Previous goes back through what was played. The settings' arrows were reversed.
- **Map modes:** uppermost row moved to the bottom (`alice_menubar.gui`). The layout is stored in scenarios, so `populate_definitions_map` adds the player and the order to older ones; saves keep working.
- **Tests:** all 30 tracks started in the game's own player; screenshots of the player and the map modes; join through the domain.
- **Backups:** Alice.exe.before-music-20261124-165554.bak, assets `.before-music-20261124-164930.bak`.
- **Unverified:** Victoria 3 in another library, without the DLC; Alt-Tab while paused by the player; small screens.
2d182258f3aabfe741949edab9ff98e5122757c5768c7ad9ad49422c44c02efc

## Build times (2026-11-24) - BUILT, NOT DEPLOYED, waiting for the owner to finish playing
- **Cause:** units, ships, forts, railroads and naval bases took 1.76x (1836) to 0.5x of the listed time, and the goods a poor administration adds (2 - efficiency) arrived at the unadjusted rate. Original: exactly the listed time (owner's saves: infantry 40, cavalry 90, railroads 365, forts 1080 days).
- **Change:** `economy.cpp`: the multiplier is 1; national unit, ship and province building projects receive goods at the adjusted rate. Factories not changed.
- **Test:** all-AI, 400 days: Divergences irregulars (listed 20) fastest 20, median 40; infantry (40) median 182; GFM irregulars (25) median 55, infantry (60) median 147, artillery (120) median 156. The medians include shortages and low construction budgets; shorter "fastest" values are cancelled projects.
- **Known, not changed:** every regiment queued in a province is paid for, though only the first is built; factory projects have the administration slowdown too, with a multiplier of 0.9 to 0.75; upgrades are paid at half the time and delivered at a tenth.
- **File:** `ready/Alice-build-times.exe`.
85e8755ce7f50ee0a039f972ba8a0670b5d1846260a41afad0a4b53e1341143d

## Builds, factories, texts, brigade limit, sphere defence (2026-11-24) - NOT DEPLOYED

- Cause (builds): countries ranked higher emptied the world market of regular clothes every day. Construction goods are now bought first; regiments, ships and factories gather all goods, then the bar runs for the listed time (days kept in the last purchased-goods slot); expansions keep half (state) / a tenth (capitalists). Queued units of a province that do not advance are no longer paid; private goods not delivered are refunded (economy.cpp/.hpp/_templates, gui_budget/province/outliner).
- Cause (texts): a settings change reset texts set once by code to the layout default ("Add Wargoal", "folder_category"); they are kept (gui_element_types).
- AI recruited per pop without the country limit (Russia 333 of 153): stops at the limit, disbands above 125% at peace; taxes fall 1% per 1% above 125% of the limit, at most 75%, for everyone (ai.cpp, nations.cpp, gui_topbar.hpp, alice.csv).
- AI great powers discredit/expel/ban in contested sphere members and put full priority there (ai.cpp). A sphere leader is not called against another member of its sphere (military.cpp, commands.cpp).
- Pause messages 10 s, not in the message log (gui_chat_window.hpp, commands.cpp).
- Tested on copies of the server saves (1843, 1860), headless. UNVERIFIED on screen: texts, bars, pause message, tooltip. Sphere bans not seen happening. Long-run factory growth not compared with the old rule.
- ready/Alice-next.exe ae1c929fef3eeb05467f1b4d9754b3774ac014e83acbb71bc7ffa1085389de7e (replaces Alice-build-times.exe); needs the changed alice.csv.
- DEPLOYED 2026-11-24 18:19 (PC, server client, installer): Alice.exe `ae1c929fef3eeb05467f1b4d9754b3774ac014e83acbb71bc7ffa1085389de7e` match=True, backup Alice.exe.before-builds-20261124-*.bak (2d182258...); alice.csv of 11 languages with backups; Setup `209b60c5eb949858a7909d170be5659f788bf0370b4315a5ef1dfb2a42980516` match=True. Server game kept: old-saves/before-builds-GFM_1872-06-07.bin; join through the domain identical.

## Latest pause message only (2026-11-24) - NOT DEPLOYED

- Chat lists show only the latest pause/resume line (gui_chat_window.hpp). Built only, not seen on screen. ready/Alice-next.exe F96685CA4C0C0A829FDA7FB7E2BB55712D926C8D303EA720594B5C76261E32BB
- DEPLOYED 20261124-182853 (PC, server, installer): Alice.exe f96685ca4c0c0a829fda7fb7e2bb55712d926c8d303ea720594b5c76261e32bb match=True backup Alice.exe.before-pausemsg-20261124-182853.bak; Setup e7a1b02d3d84b78a9b16292bc17fcf3d09b9f04b34c44388a297dafa41e03ec7.

## Join/leave messages 10 s (2026-11-24) - NOT DEPLOYED

- Joined/left lines leave the map view after 10 s and are not in the message log (chat_message::momentary; gui_chat_window.hpp, gui_graphics.hpp, commands.cpp). ready/Alice-next.exe 1CF39363AADAF9B15F2BC190AC4DC4E1C1FEB9678F56DCE3A37991C17DA8DEFE. Unverified on screen.
- DEPLOYED 20261124-183528 (PC, server, installer): Alice.exe 1cf39363aadaf9b15f2bc190ac4dc4e1c1feb9678f56dce3a37991c17da8defe match=True backup Alice.exe.before-joinmsg-20261124-183528.bak; Setup b9efa251a6f0a5663c07589a38068742f86d5747e21ac16914750125f0798e02.

## AI influence (2026-11-24) - NOT DEPLOYED

- Cause: half of each power's points went to uncontested sphere members, targets were picked almost by chance worldwide and dropped again (twice a year). Now: points for own members only when contested; five targets by worth, neighbourhood, relations, culture and progress; reviewed monthly, actions three times a month; bans/expels/discredits rivals, removes from spheres unless allied or over the infamy limit (ai.cpp, system_state.cpp).
- Four years from the 1876 server save, old/new: sensible targets and bans seen happening; number of sphered countries about equal (47/47). Unverified: a whole game, against players.
- ready/Alice-next.exe 6659070BD8334D70295911FBA758EAC7706AA4CAF480B9D5A9BE493F4C0B6A1C
- DEPLOYED 20261124-190131 (PC, server, installer): Alice.exe 6659070bd8334d70295911fba758eac7706aa4caf480b9d5a9be493f4c0b6a1c match=True backup Alice.exe.before-influence-20261124-190131.bak; Setup c30bbcfc21310293aac489521e0141962394af9fa6a9fcf13f0e2954093af287.

## observe console command (2026-11-24) - NOT DEPLOYED

- observe/spectate: plays no country (the AI takes it), again: back; no fog of war while observing; the console says it is for single player only instead of doing nothing in multiplayer (commands.cpp, map.cpp). Tested headless for half a year; unverified on screen.
- ready/Alice-next.exe CF98C8C9E98728697459DBC36E0E3B79CA36FB6CE1B67B72098D6865AF483C7A
- DEPLOYED 20261124-191350 (PC, server, installer): Alice.exe cf98c8c9e98728697459dbc36e0e3b79ca36fb6ce1b67b72098d6865af483c7a match=True backup Alice.exe.before-observe-20261124-191350.bak; Setup 66a5185f9ce059ea7203cae0184f075fe77fd8b5696e1c73d95ff568681ea705.

## Multiplayer panel centered (2026-11-24) - NOT DEPLOYED

- Cause: temp_frontend.gui places multiplayer_menu at x -483 (panel centre 190 left of the middle). on_create in gui_startup_multiplayer.cpp now centers it from its picture width; height unchanged. Built; unverified on screen.
- ready/Alice-next.exe 2A5DD26C80A9FEB585CB698A813112DAD1530553CB0FF006555396DE1DAB03D8
- DEPLOYED 20261124-215335 (PC, server, installer): Alice.exe 2a5dd26c80a9feb585cb698a813112dad1530553cb0ff006555396de1dab03d8 backup Alice.exe.before-centered-20261124-215335.bak; Setup c22d1ac24d2af6197158af11a2c47f9f002c17acbe6070bc88ffa819c27fdda8.

## New launcher (2026-11-24) - NOT DEPLOYED

- launcher_main.cpp rewritten (2600 -> 1000 lines): mods, Play, Exit, drawn with GDI+ from the installed game art; no rebuild button, no multiplayer. Play makes the scenario when missing, then starts the game and closes; "Update and play" only shows when files of the chosen mods are newer. Chosen mods are remembered (launcher_mods.txt). -preview draws to a file.
- Tested on a hidden desktop: choosing, remembering, starting GFM, preparing a new mod (9 s) and starting, Exit. Unverified: seen on the real screen by the user, scrolling/reordering, Update and play. English only.
- ready/launch_alice-next.exe 1dd856b722f136a8f98ccdeded1cd566509fc9660b00ec30961cab907ef25869
- DEPLOYED 20261124-222828 (PC, installer, server client): launch_alice.exe 1dd856b722f136a8f98ccdeded1cd566509fc9660b00ec30961cab907ef25869 backup launch_alice.exe.before-rebuild-20261124-222828.bak; Setup bb537f5b6e3cf247faf71081488a0377ff051ef906b70940402c487156e173c4.

## All of Victoria 3 music (2026-11-24) - NOT DEPLOYED

- sound_win.cpp: every mp3 of the Victoria 3 soundtrack (20, was 8) and of music packs under game/dlc, no duplicates. Opened with the Windows player (MCI); unverified in the running game.
- ready/Alice-next.exe 9ecd00980ac2a4ba616e412288820796e24cc72adf5bc97abc8daaeb2c12f49f
- DEPLOYED 20261124-224235 (PC, server, installer): Alice.exe 9ecd00980ac2a4ba616e412288820796e24cc72adf5bc97abc8daaeb2c12f49f backup Alice.exe.before-music20-20261124-224235.bak; Setup 92160f7aa721c77dd63593568b2c2ed0e2e3d6ba10830a704d5b889a92610f99.

## Selection compass, flag position (2026-11-24) - NOT DEPLOYED

- map.cpp: selection_projection (gfx/test/selection.dds, size 11, spin 0.1, additive) under selected armies and fleets; land flags 1.2 map units further left. Seen in the running game on a hidden desktop (France, one army): compass turns, under the models. Unverified: fleets, two models in one province, globe view.
- ready/Alice-next.exe aa8f077c8e7184e8d44033f78e9f64a5dd70ba63de9997c7f8a9ddb7a6d11944
- Compass tilted like the models (-0.75); seen in the running game. ready/Alice-next.exe caa64df8458d1701ec0d6131abf861e8e786713f731dd7ac06fa7a3d46e4236c
- DEPLOYED 20261124-225721 (PC, server, installer): Alice.exe caa64df8458d1701ec0d6131abf861e8e786713f731dd7ac06fa7a3d46e4236c backup Alice.exe.before-compass-20261124-225721.bak; Setup 66a7c0d1f885ddb58dce821a522c90641c6def8499788ed735f522076d634579.

## GFM main menu and background (2026-11-24) - NOT DEPLOYED

- A backdrop taller than 900 (GFM) covers the screen, without the strips; Load Game replaces Credits when the tutorial button is off screen; dead link buttons hidden (gui_nation_picker.hpp). With GFM the base background_map.dds is shown behind the map (system_state.cpp). Seen in the running game at 3440x1440.
- ready/Alice-next.exe 20f4d8a59e1af93879b01cd40a62ab464bbf58acdb66ecac413349d617939c61
- DEPLOYED 20261124-231336 (PC, server, installer): Alice.exe 20f4d8a59e1af93879b01cd40a62ab464bbf58acdb66ecac413349d617939c61 backup Alice.exe.before-gfmmenu-20261124-231336.bak; Setup 5ea56547acc45766d65ee7201e275c5a260898786f88bd284019319767aa515e.

## Music hide/shuffle, ledger on L, tooltip font (2026-11-24) - NOT DEPLOYED

- Music: assets/music_buttons.gfx/.gui + music_shuffle/hide/show.png (copied to the game folder), gui_music_player.hpp, sound_win.cpp; choices in music_player.txt. Shuffle avoids recently played tracks; off plays in list order.
- L opens the ledger, civilization map mode has no key (gui_minimap.hpp).
- Tooltips: vic_18 and its color codes, as "ToolTip" in core.gui.
- Seen in the running game on a hidden desktop. Event windows still use garamond_16.
- ready/Alice-next.exe 83a0d89a70ae1e71cb57fcef9666f331f31e77fc3923397cc460e7fc93bea9f3
- DEPLOYED 20261124-233806 (PC, server, installer): Alice.exe 83a0d89a70ae1e71cb57fcef9666f331f31e77fc3923397cc460e7fc93bea9f3 backup Alice.exe.before-tooltipfont-20261124-233806.bak; Setup 09acfa01d9bd58020feddecc5430d297392818f8b8e88e53a4d3f3bc12e241b6.

## Research tooltips, lines across the map (2026-11-24) - NOT DEPLOYED

- Technology/invention text as in the original: what it allows, numbers, separator, inventions (grey), one line per unit number; combat width with one decimal (gui_technology_window.*, gui_modifier_tooltips.cpp, modifiers.hpp). Seen in game.
- Lines: shapes (soldiers, flags, borders) on the far-side seam were stretched over the screen; 7 vertex/7 fragment shaders in assets/shaders/glsl pass map_turn and discard those. Army on the seam, 21 camera positions: lines in 21 before, 0 after.
- ready/Alice-next.exe 2f63a02fc80c89ecefa867dc80e34ce673120de90bbae96a1e98db013522ac3d
- DEPLOYED 20261124-235554 (PC, server, installer): Alice.exe 2f63a02fc80c89ecefa867dc80e34ce673120de90bbae96a1e98db013522ac3d backup Alice.exe.before-maplines-20261124-235554.bak, shaders .before-maplines-20261124-235554.bak; Setup e5e6da8bd45112c1bc978a497a8854336246516821a3c1b303cae823652a944a.

## AI aggressiveness, budget window (2026-11-25) - NOT DEPLOYED

- Compared with previous_war in a real GFM 1882 save (1836-60): wars/yr 7.0, ours 10.3 -> 7.8; fabricated 1.5, 2.5 -> 1.9; sides 3.0v2.0, 5.1v2.8 -> 2.7v2.7; over 3 years 4%, 15% -> 6%; median length 0.58 y, 1.42 -> 1.0; countries >10 infamy 24 -> 2.
- ai.cpp: AGGRESSION_BASE/UNCIV_BONUS as monthly chance, fabrication only in reach, not on stronger/friends, pays its points, infamy cap; 1.25x strength; PEACE_ defines; white peace; calls_for_help. military.cpp: only substates follow AI attacks on the weak. system_state.cpp: peace offers three times a month. Unverified: against humans, other mods, multiplayer sync run.
- Budget: satisfaction pie charts back, loans box 9 up, sliders beneath (gui_budget_window.hpp). Seen in game.
- ready/Alice-next.exe 5e132c9314b311951f0e057790f57bcaf265757d4d1686bd7b17d0d7539dc892
- DEPLOYED 20261125-004250 (PC, server, installer): Alice.exe 5e132c9314b311951f0e057790f57bcaf265757d4d1686bd7b17d0d7539dc892 backup Alice.exe.before-aiwars-20261125-004250.bak; Setup 1e2d8d4988bacde73744ace930fb0d4686ac3293a1972f23015dcbc96eda9ad8.

## Lobby text, 1836 (2026-11-25) - NOT DEPLOYED

- year_label hidden; New Game row shows the scenario start (was the define start, 1830 in GFM), bookmark of the same date not listed; new scenarios take the 1836 bookmark first (parsers_declarations.hpp, also launcher). Seen in the lobby.
- Needs checked against GFM saves 1839/41/51/59: life needs of great powers 95-99% full there too; no change. China much poorer than the original (everyday 0.02 against 0.6).
- ready/Alice-next.exe ceea52f30e35d2b8aa210dabf2ec995c48a558c3e994d06ad670b4d810bc139c, launch_alice-next.exe 7380414b7afd98a947a455334b0a8463821d28e3b229973c969d1fff90bf17c9
- Title restored instead: WORLD_YEAR, never the placeholder. ready/Alice-next.exe 429fb28a58c2e9fcecea980b2e417a8fd40279b6fcdf9bd0c00140ddf1e3042f
- DEPLOYED 20261125-011403 (PC, server, installer): Alice.exe 429fb28a58c2e9fcecea980b2e417a8fd40279b6fcdf9bd0c00140ddf1e3042f, launch_alice.exe 7380414b7afd98a947a455334b0a8463821d28e3b229973c969d1fff90bf17c9 backups .before-lobby-20261125-011403.bak; Setup bb6ebf65416ee0290836056ded082f09616c1ffc09616834b82a6fd8200cb86d.

## Double armies, 1830 start, budget pies (2026-11-25) - NOT DEPLOYED

- system_state.cpp: a country list in history/units/<start year> replaces the general one (both were loaded: RUS 199 brigades, files and real saves 97-102; now 100).
- ready/scn: EC101000-0.bin (GFM 1836, count 13, checksum of EC0F0F00 so saves fit; loads bookmark 1830 and GFM_1876 and runs 400 days), bookmark_gfm-1830-1-1.bin, bookmark_van-1861-7-1.bin (replaces glaeomcp).
- Pies: everyday from 25%, life from 95%; inferred from saves (AUS 1830.1.25 poor 34/65). Middle class everyday needs lower than the original (AUS .28 against .71): not changed.
- ready/Alice-next.exe 609de44b14094e4850407d6945d7bd41fb8bcf179cbafbf3380510f1be1f0438
- DEPLOYED 20261125-013616 (PC, server, installer, scenario EC101000, bookmarks): Alice.exe 609de44b14094e4850407d6945d7bd41fb8bcf179cbafbf3380510f1be1f0438, launch_alice.exe 6496353957f33e160cf159528d5708cc8f47ce10b9749bda1dcf9ae030dc6f2a backups .before-armies-20261125-013616.bak; Setup 9526d028a74a381a802906df6d5453b22996d04df7af96fd7d8bfa6ed8294e78.
