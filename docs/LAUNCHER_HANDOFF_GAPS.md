# Launcher handoff: engine gaps and conflicts

This compares the launcher's engine contract with the engine as of 2026-12-14. The contract is ENGINE-HANDOFF.md ("interface 1") in the launcher repository.

Nothing here is implemented yet. Multiplayer and session work stay out of scope until the UI-readiness goal ends. The aim is to record what the engine must grow, so that current work does not make it harder.

Paths are relative to this repository. WPW means `src/extension/world_preview_win.cpp`.

## Where the engine stands

| Contract area | Engine today | Gap |
| --- | --- | --- |
| Invocation `--eu4-map-ui ASSET EU4 [--layer D P]...` | Matches. Dispatched in `src/entry_point_win.cpp:140`; layers are read in WPW near 4821–4871 and passed through `mercator::eu4::read_mounted_mod` into the importer's file overlay. | None. The launcher's current boundary works. |
| `--launcher-capabilities`, `--launcher-session`, framed JSON control on pipes | Absent. | All new: a control-channel module, a state machine and the exit codes. |
| Headless execution | Absent. The simulation runs inside the window's frame loop (`update_calendar`, WPW ~1512, called from the loop ~10016). `MERCATOR_HIDDEN_WINDOW` only hides the window; OpenGL and the UI still run. `MERCATOR_CLOCK_PROFILE` runs N days before the loop, which is the nearest thing to a batch runner. | The daily step must be split from the view into a world object that runs without a window or GL context. The same split would end the monthly UI freeze. |
| Linux | No EU4 mode. `CMakeLists.txt:616` stops configuration on non-Windows, and `src/entry_point_nix.cpp` has no EU4 dispatch. | A Linux headless target is needed. The importer and simulation headers must build without Win32. |
| `newGame{pin,seed,startDate,country}` | The country can be chosen (`choose_country`, WPW:551; `MERCATOR_START_TAG` headless, WPW ~5181). The seed is `MERCATOR_SEED` (`src/extension/eu4_preview_events.hpp:480`; default 1444). The start date is fixed: `load_scenario(files, 14441111)` at `src/extension/eu4_preview_import.hpp:150`. | The seed and date must become parameters, not environment variables. The date is limited by what the SDK scenario loader supports. The lobby's date arrows are greyed for this reason. |
| Player commands (`command::payload`, schema-numbered codecs) | The EU4 mode does not use `src/gamestate/commands.hpp`. UI actions change state directly in `activate_ui` (WPW ~900–1400): loans, advisors, buildings, reforms, states, missionaries, ideas, declarations of war. | The largest structural gap. Every player action needs a command type with a fixed-width codec, a legality check and one apply path, run at a tick boundary. The UI would then send commands instead of calling `preview_*` directly. |
| Where state lives | Nearly all EU4 state is in `preview_catalog` (`src/extension/world_preview_catalog.hpp:717`; countries, armies, wars, trade vectors and so on). Alice's dcon `state.world` holds only import-time geography, ownership, the date and the local player. | Alice's existing `sys::write_save_section`, `get_save_checksum` and `network::*` functions cover dcon only. They do not reach the catalog, so the contract's reuse of them does not apply to the EU4 mode as is. |
| Save, snapshot and scenario codecs (`MCV1`/`MCS1`/`MCR1`) | None. `src/extension/eu4_preview_save_state.hpp` is a read-only day-zero parity importer, not a save. | A versioned, bounded serializer for the whole catalog plus the RNG streams, pending orders and future events. It must decode into a temporary world and swap only after validation. |
| State hash (`MC-STATE1`) | None. | Needs the canonical serializer above. The contract's ordering rules (stable IDs, sorted maps, fixed-width little-endian values, no non-finite floats, normalised negative zero) apply. |
| RNG streams | Eight `std::mt19937` members (WPW ~359–367: military, event, AI spend/build/war/rival/alliance, colony), seeded deterministically. Their state is not serialised. "Random Nation" uses `std::random_device` (WPW ~936). | The stream states go into the snapshot. Random Nation is lobby-only and can keep a separate RNG, but must never touch simulation streams. |
| Determinism | The simulation uses `double` throughout. Some AI scoring runs with `std::execution::par` (`eu4_preview_ai_alliances.hpp:440,650`, `eu4_preview_events.hpp:6036`). The work reads state only and its results are applied in order; `MERCATOR_SERIAL_AI=1` forces serial. There are about 260 uses of `std::unordered_map`/`set` in the extension; whether any iteration order reaches a result has not been audited. | Cross-platform lockstep needs (a) an audit of unordered iteration feeding results, (b) a check that parallel scoring is order-independent (it appears to be), and (c) one floating-point model (no fast-math, the same libm results) on Windows and Linux, or platform fixtures that prove equality. Until then Windows-to-Linux lockstep is unproven. |
| `rulesSha256`, `scenarioSha256`, `simulationSha256` | No hashing of mounted files in this repository (the SDK was not inspected). | Hash the effective virtual file tree after layering, with the contract's leaf format. The overlay already knows the effective files, so this is a hook in the importer's `DataFiles`. |
| Cosmetic layers (`COSMETIC_UNSAFE`) | The engine does not tell cosmetic files from gameplay files; every layer feeds one overlay. | A classification of which virtual paths affect the simulation. `interface/`, `gfx/`, `sound/`, `music/` and most `localisation/` are cosmetic. `common/`, `history/`, `events/`, `decisions/`, `missions/` and `map/` adjacency/definition data are gameplay. Localisation used by scripted conditions needs care. |
| AI takeover and hand-back | Every non-player country runs AI; the player is `state.local_player_nation`. | Seats need a per-country controller flag (human or AI) that the daily step respects, switched at a tick boundary. |
| Tag change keeps the seat | Not modelled; there is one local player. | Seat to country mapping must live outside the country entry, so a tag change moves the seat with it. |

## Conflicting assumptions

1. **Engine areas named in the contract.** The contract lists Alice's `serialization.hpp`, `network.hpp` and `commands.hpp` as candidates for adapters. Those serve Alice's Victoria 2 dcon world. The EU4 mode keeps its state in `preview_catalog`, so new EU4 codecs are needed rather than adapters over Alice's.
2. **"Include engine simulation tables" in `scenarioSha256`.** Mercator reads every rule through the mod overlay and defines, by design (mod compatibility is a standing requirement). Few simulation tables exist outside the file tree, but eu4.exe-derived constants written into the code do. Those belong in `rulesSha256` (the build), not the scenario tree.
3. **Start date.** The contract's `newGame.startDate` assumes any bookmark date can start. The engine imports one date per process (the SDK scenario at 1444.11.11). Other dates need SDK support first.
4. **Exit codes.** The engine reports failures today by writing `<output>.txt` and exiting 1 (hidden test runs), or with a dialog unless `ALICE_NO_DIALOGS=1`. Session mode must suppress all dialogs and map failures to codes 2–6.
5. **Deterministic file set versus UI assets.** `assets/eu4-preview/campaign.gui` is read at runtime and is a UI file. It must count as cosmetic, or a client UI change would raise `COSMETIC_UNSAFE`.
6. **Threading.** The control channel needs a heartbeat every 5 seconds during prepare (up to 120 s). Import currently runs on the main thread before the window loop, so heartbeats need their own thread or progress callbacks from the importer.

## Missing interfaces, in a suggested order

1. A world object holding the catalog, the dcon world and the RNG streams, with `advance_day()` and no Win32 or GL dependency. Headless mode and a Linux build both follow from it.
2. Start parameters (seed, country, start date when the SDK allows) passed in, not read from the environment.
3. A command layer for every current player action: a numbered schema, fixed-width codec, legality check and apply at a tick boundary. The UI would route through it.
4. A canonical catalog serializer: snapshot, save and the state hash, with a versioned field inventory.
5. A virtual file tree hash and a cosmetic/gameplay path classification in the importer overlay.
6. Seat and controller state per country, for AI takeover, hand-back and tag changes.
7. The control channel itself (capabilities and session), last: it only wraps 1–6.

## What current work should keep in mind

- New player actions should go through one function per action that takes plain values. Avoid reaching into UI state from simulation code, so each function can later become a command apply.
- New simulation state goes in the catalog with stable integer IDs. Avoid pointers or iteration-order-dependent containers in state that affects results.
- New randomness comes from the existing seeded streams, never `std::random_device` or `rand()`, outside lobby-only cosmetics.
- Keep import and the daily step free of new window or GL calls.
