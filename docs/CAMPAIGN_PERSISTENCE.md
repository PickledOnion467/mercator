# Campaign persistence: the engine side (Harbor #26)

Owner: Claude (engine). Counterpart: Codex (Mercator.Eu4Save, launcher, analyzer). This file is the engine's half of
the contract in `saves/docs/INTEGRATION.md`: native `.eu4` is the durable revision, an optional hash-bound sidecar holds
engine-private precision, MCS1 stays a transient reconnect snapshot.

## Entry points (src/extension/world_preview_win.cpp, struct `preview`)

All run on the interface thread. Each holds the simulation only between two days.

| Call | What it does |
|---|---|
| `sim_transaction(f, command = true)` | Runs `f` on the authoritative state between two days (worker thread or not). A top-level call with `command = true` adds 1 to `command_sequence`. Every player input (window message) goes through it, threaded or not. |
| `preview_campaign_capture capture_campaign()` | Copies the authoritative state at the current day boundary into an owned value and returns it; the simulation continues as soon as the copy is made. Encode it (CatalogCapture, the native writer, the sidecar) on any thread afterwards. Not counted as a command. |
| `std::string replace_campaign(preview_campaign_capture)` | Validates the capture against the loaded content (`preview_campaign_validate`), pauses the clock, swaps the state in, sets date, player, dice, pulse month and `command_sequence`, invalidates the evaluator's day caches (`preview_campaign_epoch`) and rebuilds the map's ownership views, labels and panels. Returns empty on success; otherwise the reason, with the previous state kept (also when installing throws). Not counted as a command. |
| `uint64_t command_sequence` | The last committed command transaction (`lastSeq`). |
| `catalog.campaign_tick` | Days simulated since the campaign began (`tick`). |

## The capture (src/extension/world_preview_campaign.hpp)

`preview_campaign_capture`:
- `catalog`: the transferred members of `preview_catalog` (everything the days or a command change), copied by
  `preview_campaign_copy_state`. The kept members (static content, interface caches; world_preview_snapshot.hpp) are
  left empty and come from the loaded content on replacement;
- `date` (raw `sys::date::value`; `sys::date(v)` stores v + 1), `player` (compact country index), `tick`,
  `last_sequence`, `event_months` (the pulse counter);
- `dice`: the day step's eight `std::mt19937` streams, in the order military, event, ai_spend, ai_build, ai_war,
  ai_rival, ai_alliance, colony;
- `content_key`: `preview_campaign_content_key` (provinces' original ids, event ids, unit types, active DLCs).

`preview_campaign_validate` refuses: another format, other content, a different province count or owner/controller
table size, a country renamed at a content-defined index, fewer countries than the content, a player out of range, an
owner or controller that is not a country, a negative date.

State that used to live outside the catalog and now travels with it:
- the AI strategy's threat and befriend lists (`catalog.ai_lists`, rebuilt every 30 days; eu4.exe keeps them in the
  AI strategy). They were a static: a resumed game rebuilt them on another day;
- the first-day estate pass flag (`catalog.estate_start_day_done`; was a static `first_day`).

## Wars: parties and losses (Harbor #197-#206)

`preview_catalog::war`:
- `attackers`, `defenders`: in join order. Every party joins on `start` (the declaration day; 0 for the history's
  wars): the leader, its subjects with joins_overlords_wars, coalition members and their subjects, then the defender's
  allies who accept the call, then the attacker's (`preview_war_sides`). The engine has no separate peace: nobody
  leaves before the war ends, so a native history is add_attacker / add_defender on `start` in vector order.
- `participants`: one per party, attackers then defenders in side order (`preview_war_sync_participants`, called at
  the declaration, the history import and every recorded loss), each `{country, losses[21]}`. `losses` is
  `losses.members` in 7 triples: infantry 0, cavalry 3, artillery 6, heavy 9, light 12, galley 15, transport 18; each
  base + 0 battle, + 1 attrition, + 2 captured. Men for regiments, ships for fleets; doubles, unrounded (round when
  writing). Credited to the unit's owner (`preview_war_record_loss`): battle and assault losses to the war in which the
  owner fights the other side's unit owner (assaults: the province's controller), attrition to the owner's oldest war
  (which war eu4.exe credits is not traced). Land captured slots stay 0. Not recorded yet: losses from disbanding,
  shattered retreats and naval attrition (Mercator has none of the latter).
- `MERCATOR_STATE_DUMP=<path>` also writes `<path>.wars`: each war's name, then a line per party with its tag and the
  21 rounded values.

## Verification

`MERCATOR_CAMPAIGN_ROUNDTRIP=<day>` with `MERCATOR_CLOCK_PROFILE=<days>` (tools/eu4_parity/run_game.ps1 passes the
environment through): capture at that day, finish the run, replace with the capture, run the same days again. It prints
`campaign day <date> <digest>` every day of both passes and `campaign digest direct|replay` at the end, and writes the
direct run's state dump to `<MERCATOR_STATE_DUMP>.direct`. `preview_campaign_digest_text` is the digested text (owners,
controllers, countries' treasury, manpower, stability, prestige, corruption, power, tech, allies, loans; armies and
regiments; wars; both event queues; the fired set; the dice; tick and day).

Results (seed 7, vanilla): capture at 200 of 400 days, and at 900 of 1100: identical digest every day and identical
state dumps. Before `ai_lists` moved into the catalog the 400-day test diverged on the first replayed day.

`MERCATOR_CAMPAIGN_DUMP_AFTER_REPLACE=<file>`: right after a successful `replace_campaign`, writes the date, player,
sequence, pulse month and `preview_campaign_digest_text` to `<file>` and the state dump to `<file>.state`. Use it on a
cold install and on an in-memory replace at the same tick, then diff the two.

## Who owns what

| Piece | Owner | Status |
|---|---|---|
| Capture, validation, replacement, command sequence, tick (files above) | Claude | done, in-process round trip exact |
| Frame producer `CatalogCapture.hpp` (catalog -> `mercator.eu4.frame/1`) | Codex | exists; reads `capture.catalog` and the capture's date |
| Frame -> native `.eu4`, sidecar, `CampaignStore`, receipts | Codex | exists, offline-verified |
| `.eu4` (+ sidecar) -> frame | Codex | the library parses native saves |
| Frame + sidecar -> `preview_campaign_capture` (the mid-game importer) | Claude | not started: the next engine task |
| Save / load triggers in the client (menu, autosave, dedicated checkpoint) | Claude (engine UI), Codex (launcher receipts) | not started |

## Integration point for the adapter

In a host or test build: `auto capture = view.capture_campaign();` then hand `capture.catalog`, `capture.date` and the
private fields (dice, tick, `last_sequence`, `event_months`) to the frame producer and sidecar writer off the
interface thread. For a cold resume: start the same content (same game folder, mods, DLC), build a
`preview_campaign_capture` from the native file and sidecar, and call `view.replace_campaign(std::move(capture))` before
the clock runs; on a non-empty result keep the fresh game and report the reason.

## Not covered yet

- A cold resume from `.eu4` needs the frame -> catalog importer (above). Until then only an in-process capture can
  be resumed exactly.
- Interface state (map mode, camera, open windows, clock speed) is not part of a capture; the clock is paused on
  replacement.
- Map modes other than political, empire and occupation rebuild their palettes when next selected.
