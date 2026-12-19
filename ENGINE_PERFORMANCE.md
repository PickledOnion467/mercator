# Engine performance

Simulation speed work of 2026-12-19, all on the CPU, with unchanged results. Baseline: d5cf2b1.

## Result

EU4 1.37.5 input (fingerprint A3A7B7D558D9), headless, Ryzen 7 7800X3D, default seed. Time is the day steps' wall time.

| Build | 1100 days, median of 3 | All threads' CPU | 20 years (7300 days), one run | Peak memory, 20 years |
|---|---|---|---|---|
| Baseline d5cf2b1 | 41.8 s | 172 s | 268.6 s | 394 MB |
| Code changes (63402f1) | 30.1 s (1.39x) | 123 s | 187.9 s (1.43x) | 395 MB |
| Code changes + PGO | 27.0 s (1.55x) | 108 s | 174.6 s (1.54x) | 395 MB |

The goal was 2-3x. This is about 1.55x; what stands in the way is under "Remaining bottlenecks".

Timings vary by 5-10% between runs. Other engine runs shared the machine that day: one of the three 1100-day runs of the
code-changes build and the 20-year PGO run overlapped with one, so the PGO figure for 20 years is, if anything, too slow.

Seconds per game year (20-year runs): the baseline takes 12.4-14.3 s in every year after the first, the PGO build
7.6-9.7 s. No campaign longer than 20 years was run, so nothing here describes the 1600s or later.

## Commits

| Commit | Change |
|---|---|
| 13af889 | Scans for a country's provinces vectorised, trigger values no longer copied, AND/OR/NOT answered first |
| cb433a9 | Army strengths in one pass, cheaper discovery, war and state lookups |
| 631f1d6 | Development costs kept until a purchase changes them, mission areas from the place index |
| ad17057 | PGO option (MERCATOR_PGO, off by default), frozen benchmark input with a fingerprint |
| 63402f1 | Rebel armies check the battles being fought instead of every battle of the campaign |

## Checks

| Check | Result |
|---|---|
| State and unit dumps, 1100 days, all builds | identical: 4A6B080FF366D7F8 / CD199F857443DCAD |
| State and unit dumps, 7300 days, all builds | identical: 318D82E5BC5AFE75 / 5474B361D5498E3E |
| AI on one thread (MERCATOR_SERIAL_AI=1), PGO build | identical at 1100 days |
| Process limited to 2 logical processors, PGO build | identical at 1100 days |
| Capture at day 365, replace, replay to day 730 | same digest as the direct run |
| mercator_sim_tests, mercator_ui_runtime_tests | exit 0 (run on the normal build, not on the PGO link) |
| Independent run by Codex | 13af889 and cb433a9 equal the baseline, parallel and serial, on 1.37.5 and on the older input |

Codex has not yet checked 631f1d6, ad17057 or 63402f1.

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
- PGO trains for 500 days and is measured on 1100 and 7300. It is an option, not the default: it needs a training run, and
  the profile must be made again after code changes.
- Work is listed or cached inside one pass where possible. A cache that lives longer needs rules for when it expires.

## Remaining bottlenecks, in order

1. **Rebels fight nobody, every day.** preview_rebels_day starts a battle for a rebel army even when no hostile army is in
   its province, so the battle list reached 162,697 in 20 years and never shrinks. Allocated memory grew from 248 to
   286 MB over the same time. Tested in a throwaway build: skipping the empty case gives 2,155 battles after 10 years
   instead of 34,975. It also changes how campaigns turn out (the rebels are no longer held up), so it is not applied; it
   needs the owner's decision.
2. **Script triggers**: about a quarter of the main thread's time late in a campaign, much of it comparing and hashing
   text. Turning keys into numbers when scripts load is the largest single gain left, and the largest change.
3. **Text keys for modifiers, opinions and flags**: the same problem in the country data; about 5-8%.
4. **Alliance and war choices** (ai_alliance_day, 18% over 20 years): casus belli checks repeated for the same pair of countries.
5. **Work still on one thread**: mission checks and power spending. Threads cost more than they save for small jobs today:
   waiting on them is about 4%.
