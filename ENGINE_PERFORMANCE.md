# Engine performance

Speed work of 2026-12-19 on the processor side of the engine, with unchanged campaign results. Baseline: d5cf2b1.

## Result: the simulation

EU4 1.37.5 input (fingerprint A3A7B7D558D9), headless, Ryzen 7 7800X3D, default seed. Time is the day steps' wall time.

| Build | 1100 days, median of 3 | All threads' CPU | 20 years (7300 days), one run | Peak memory, 20 years |
|---|---|---|---|---|
| Baseline d5cf2b1 | 37.7 s | 170 s | 254.0 s | 396 MB |
| Code changes (f0811b5) | 24.7 s (1.53x) | 104 s | 161.6 s (1.57x) | 397 MB |
| Code changes + PGO | 22.5 s (1.67x) | 93 s | 147.2 s (1.73x) | 395 MB |

The goal was 2-3x. This is about 1.7x with PGO; what is left is under "Remaining bottlenecks". The CPU column includes
loading. The commits after f0811b5 change only drawing and the interface's copy of the game, so these times were not
taken again for them.

These runs had the machine to themselves, and the three runs of each build agree within 3%. Compare only times taken in
the same session. No campaign longer than 20 years was run, so nothing here describes the 1600s or later.

## Result: frames

Hidden window, 3440x1421, playing France from the start at speed 5, 740 frames a run, normal builds (no PGO). Two runs of
each build (four of 669dca3). Frame times include the GPU's work.

| Build | Median frame | 95th percentile | 99th percentile | Days per second, same 1050 days |
|---|---|---|---|---|
| Baseline d5cf2b1 | 49 ms | 94-103 ms | 926-932 ms | 19.4-19.7 |
| Simulation work (f0811b5) | 52-53 ms | 897-901 ms | 923-928 ms | 29.7-29.9 |
| Province name fix (669dca3) | 50-51 ms | 88-93 ms | 103-112 ms | 24.1-26.4 |
| Faster snapshot copy (7c5a969) | 53 ms | 88-89 ms | 105-108 ms | 29.2-29.3 |

- The freeze of about 0.95 s came whenever a province changed hands: every province name on the map was laid out again.
- The median frame did not get faster. At speed 3 it is 47 ms in the first three builds (7c5a969 not measured), about 21
  frames per second. The timed drawing sections add up to about 22 ms of that; the rest is mostly waiting for the GPU.
- Once the campaign runs, single frames of 270-400 ms still occur, about one a run; cause not looked into.

## Commits

| Commit | Change |
|---|---|
| 13af889 | Scans for a country's provinces vectorised, trigger values no longer copied, AND/OR/NOT answered first |
| cb433a9 | Army strengths in one pass, cheaper discovery, war and state lookups |
| 631f1d6 | Development costs kept until a purchase changes them, mission areas from the place index |
| ad17057 | PGO option (MERCATOR_PGO, off by default), frozen benchmark input with a fingerprint |
| 63402f1 | Rebel armies check the battles being fought instead of every battle of the campaign |
| f124f19 | Province ids, tags and opinion modifiers in triggers looked up in tables instead of searched for |
| f0811b5 | Casus belli conditions once per country, cheaper unity, opinion and state lookups |
| 2ed1a0c | Mod graphics test brought up to date (test only; it failed on the baseline too) |
| 669dca3 | A renamed province lays out only its own name; tools/perf/frames.ps1 |
| 7c5a969 | The interface's copy of countries and provinces on several threads, nine load-time tables no longer copied |

## Checks

| Check | Result |
|---|---|
| State and unit dumps, 1100 days: baseline, f0811b5 and its PGO build, 7c5a969 with PGO | identical: 4A6B080FF366D7F8 / CD199F857443DCAD |
| State and unit dumps, 7300 days, the same builds | identical: 318D82E5BC5AFE75 / 5474B361D5498E3E |
| AI on one thread (MERCATOR_SERIAL_AI=1), 7c5a969 with PGO | identical at 1100 days |
| Process limited to 2 logical processors, PGO build of f124f19 | identical at 1100 days; not repeated since |
| Capture at day 365, replace, replay to day 730, 7c5a969 with PGO | same digest as the direct run |
| Drawn game at day 400: 669dca3, 7c5a969, 7c5a969 without the simulation thread | same state dump |
| All 14 mercator tests, 11 of them drawing, hidden window, 7c5a969 with PGO | pass |
| Province names after a change of owner against a full layout | equal bit for bit (in mercator_gpu_eu4) |
| Campaign start images, France and Muscovy, f0811b5 against 669dca3 | identical |
| Independent run by Codex | 13af889, cb433a9, 631f1d6 and 63402f1; f124f19 and f0811b5, each with and without PGO: equal to the baseline at 1100 days, parallel and serial. At 7300 days: all of these but 13af889 and cb433a9 |

Codex has compiled 7c5a969 in its own adapter but not run it yet. Its campaign and mod trials cover its adapter, not this
list.

Not run: multiplayer; long campaigns with large mods (only a small synthetic mod is in the tests); writing and loading a
save file with these builds.

## How to repeat it

    python tools/perf/make_input.py "<EU4 folder>" build-engine/perf/input137
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/perf/bench.ps1 -Exe <exe> -Game build-engine/perf/input137 -Days 1100 -Runs 3 -Label x
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/perf/pgo.ps1 -Game build-engine/perf/input137

- Compare hashes only between runs with the same `input=` value. Steam changed the install twice in two days; the hashes
  0ED1B6D384060845 / 3118991B56B1933C belong to the temporary 1.31.0 install.
- bench.ps1 waits for other engine runs and compilers, and marks a run as DISTURBED when one started during it.
- frames.ps1 takes the same -Exe and -Game and measures frames with a hidden window; -Frames, -Speed, -Width and -Height
  set the run. It needs the GPU to itself.
- -Serial, -Affinity, -RoundTrip and -Memory run the other checks; -SampleFromDay writes a sampled profile. For a copied
  build, set _NT_SYMBOL_PATH to its folder, or the profile has no names.
- The input needs the same DLCs enabled: the import reads their names from the game's own game.log.
- pgo.ps1 leaves the build folder in PGO mode. Go back with `cmake -S . -B build-engine -DMERCATOR_PGO=OFF`.

## Decisions

- Results must stay bit for bit the same, so a change that alters any dump is rejected, however small.
- PGO trains on one core with the light profiler (/FASTGENPROFILE): about 4 minutes. /GENPROFILE took over 20.
- PGO trains for 500 days and is measured on 1100 and 7300. It is an option, not the default: it needs a training run, and
  the profile must be made again after code changes.
- The interface's copy leaves out members that only the import writes (preview_for_kept_members). A campaign capture leaves
  them out too, so code that restores one must take them from the loaded game, not from the capture.
- Work is listed or cached inside one pass where possible. A cache that lives longer needs rules for when it expires.

## Remaining bottlenecks, in order

1. **Rebels fight nobody, every day.** preview_rebels_day starts a battle for a rebel army even when no hostile army is in
   its province, so the battle list reached 162,697 in 20 years and never shrinks. Allocated memory grew from 248 to
   286 MB over the same time. Tested in a throwaway build: skipping the empty case gives 2,155 battles after 10 years
   instead of 34,975. It also changes how campaigns turn out (the rebels are no longer held up), so it is not applied; it
   needs the owner's decision.
2. **Script triggers**: the most-used checks now use tables. Left are the long chain of comparisons that rarer keys walk
   through (about 7% of the main thread), looking up each key's number again on every
   check (2%), and is_religion_enabled, which reads every province.
3. **Text keys for modifiers, opinions and flags**: country modifiers alone take about 3% in hashing their names.
4. **Alliance and war choices** (ai_alliance_day, about a fifth of the day steps before f0811b5), opinions above all.
5. **Work still on one thread**: mission checks and power spending. Threads cost more than they save for small jobs today:
   waiting on them is about 4%.
6. **Drawing at 3440x1440**: about 47 ms a frame. The GPU's share is the larger part, and GPU work is paused by the owner.
   On the processor's side: interface painting (about 7 ms a frame at speed 5), terrain (7 ms), models (6 ms).
