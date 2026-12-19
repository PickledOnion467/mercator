# Engine performance

Simulation speed work of 2026-12-19, all on the CPU, with unchanged results. Baseline: d5cf2b1.

## Result

EU4 1.37.5 input (fingerprint A3A7B7D558D9), headless, Ryzen 7 7800X3D, default seed. Time is the day steps' wall time.

| Build | 1100 days, median of 3 | All threads' CPU | 20 years (7300 days), one run | Peak memory, 20 years |
|---|---|---|---|---|
| Baseline d5cf2b1 | 37.1 s | 165 s | 252.6 s | 395 MB |
| Code changes (f124f19) | 25.2 s (1.47x) | 111 s | 164.0 s (1.54x) | 396 MB |
| Code changes + PGO | 22.8 s (1.63x) | 102 s | 149.3 s (1.69x) | 396 MB |

The goal was 2-3x. This is about 1.6-1.7x; what is left is under "Remaining bottlenecks".

These runs had the machine to themselves, and the three runs of each build agree within 2%. Earlier runs of the same day,
with other work going on, gave slower times for every build; compare only times taken in the same session.

Seconds per game year after the first two, 20-year runs: baseline 11.4-14.1 s, code changes 7.8-8.6 s, PGO 7.0-7.8 s. The optimised builds
do not slow down over the 20 years. No longer campaign was run, so nothing here describes the 1600s or later.

## Commits

| Commit | Change |
|---|---|
| 13af889 | Scans for a country's provinces vectorised, trigger values no longer copied, AND/OR/NOT answered first |
| cb433a9 | Army strengths in one pass, cheaper discovery, war and state lookups |
| 631f1d6 | Development costs kept until a purchase changes them, mission areas from the place index |
| ad17057 | PGO option (MERCATOR_PGO, off by default), frozen benchmark input with a fingerprint |
| 63402f1 | Rebel armies check the battles being fought instead of every battle of the campaign |
| f124f19 | Province ids, tags and opinion modifiers in triggers looked up in tables instead of searched for |

## Checks

| Check | Result |
|---|---|
| State and unit dumps, 1100 days, all builds | identical: 4A6B080FF366D7F8 / CD199F857443DCAD |
| State and unit dumps, 7300 days, all builds | identical: 318D82E5BC5AFE75 / 5474B361D5498E3E |
| AI on one thread (MERCATOR_SERIAL_AI=1), PGO build | identical at 1100 days |
| Process limited to 2 logical processors, PGO build | identical at 1100 days |
| Capture at day 365, replace, replay to day 730 | same digest as the direct run |
| mercator_sim_tests, mercator_ui_runtime_tests | exit 0 (run on the normal build, not on the PGO link) |
| Independent run by Codex | 13af889, cb433a9, 631f1d6 and 63402f1 equal the baseline at 1100 days, parallel and serial; 631f1d6 and 63402f1 also at 7300 days |

Codex has not yet checked f124f19 or the PGO build.

Not run: GPU tests and anything that draws (paused by the owner), so no frame times; mods; multiplayer; writing and
loading a save file (the capture check stays in memory).

## How to repeat it

    python tools/perf/make_input.py "<EU4 folder>" build-engine/perf/input137
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/perf/bench.ps1 -Exe <exe> -Game build-engine/perf/input137 -Days 1100 -Runs 3 -Label x
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/perf/pgo.ps1 -Game build-engine/perf/input137

- Compare hashes only between runs with the same `input=` value. Steam changed the install twice in two days; the hashes
  0ED1B6D384060845 / 3118991B56B1933C belong to the temporary 1.31.0 install.
- bench.ps1 waits for other engine runs and compilers, and marks a run as DISTURBED when one started during it.
- -Serial, -Affinity, -RoundTrip and -Memory run the other checks; -SampleFromDay writes a sampled profile. For a copied
  build, set _NT_SYMBOL_PATH to its folder, or the profile has no names.
- The input needs the same DLCs enabled: the import reads their names from the game's own game.log.
- pgo.ps1 leaves the build folder in PGO mode. Go back with `cmake -S . -B build-engine -DMERCATOR_PGO=OFF`.

## Decisions

- Results must stay bit for bit the same, so a change that alters any dump is rejected, however small.
- PGO trains on one core with the light profiler (/FASTGENPROFILE): about 4 minutes. /GENPROFILE took over 20.
- PGO trains for 500 days and is measured on 1100 and 7300. It is an option, not the default: it needs a training run, and
  the profile must be made again after code changes.
- Work is listed or cached inside one pass where possible. A cache that lives longer needs rules for when it expires.

## Remaining bottlenecks, in order

1. **Rebels fight nobody, every day.** preview_rebels_day starts a battle for a rebel army even when no hostile army is in
   its province, so the battle list reached 162,697 in 20 years and never shrinks. Allocated memory grew from 248 to
   286 MB over the same time. Tested in a throwaway build: skipping the empty case gives 2,155 battles after 10 years
   instead of 34,975. It also changes how campaigns turn out (the rebels are no longer held up), so it is not applied; it
   needs the owner's decision.
2. **Script triggers**: the most-used checks now use tables. Left are the long chain of comparisons that rarer keys walk
   through (about 7% of the main thread when last sampled, before f124f19), looking up each key's number again on every
   check (2%), and is_religion_enabled, which reads every province.
3. **Text keys for modifiers, opinions and flags**: country modifiers alone take about 3% in hashing their names.
4. **Alliance and war choices** (ai_alliance_day, 21% over 20 years in the PGO build): casus belli checks repeated for the same pair of countries.
5. **Work still on one thread**: mission checks and power spending. Threads cost more than they save for small jobs today:
   waiting on them is about 4%.
