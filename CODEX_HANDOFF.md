# Handoff: EU4 parity work on Mercator

You are continuing work on **Mercator**, an EU4-style front end in this repository (`C:\Users\user\GrandStrategyProjects\Project-Alice-Engine`, branch `integration/eu4-interface`). The long-running goal is parity with Europa Universalis IV. Every rule should come from EU4's own data or its decompiled executable, not from memory or guesswork.

## Hard rules

- **Read only:** do not modify the EU4 install at `D:\SteamLibrary\steamapps\common\Europa Universalis IV`.
- **Hands off:** do not modify the original Victoria II Project Alice code, the multiplayer server, or the pinned SDK at `C:/Users/user/Documents/Codex/2026-11-25/co/work/mercator-sdk-pinned`.
- **Never fabricate simulation values.** If a value is unknown, show `-` with a tooltip saying why. Mark approximations in code comments and in the docs.
- **No AI work:** do not work on the AI (diplomacy acceptance, army AI and so on). The owner will decompile EU4 for it later. Peace offers below 100% war score therefore stay "needs the AI's acceptance".
- **Do not launch EU4** or Mercator windows the owner has open. Mercator study runs (below) are fine.
- **Git:** commit in small steps on the current branch. Never push. End every commit message with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- **Privacy:** keep the owner's personal data out of anything sent to outside services.

## Build, test, study

- **Build:** `cmake --build build-engine --config Release --target Alice mercator_ui_runtime_tests --parallel 6`
  Warnings are errors; watch for shadowing (C4457/C4456) and the Windows `small` macro.
- **Tests:** `ctest --test-dir build-engine -C Release -R '^mercator_(ui_runtime|gpu_)' -E mod` (11 should pass).
- **Study runs (PowerShell, from `build-engine`):**
  ```
  $env:ALICE_NO_DIALOGS='1'; $env:MERCATOR_DATA_DIR="$PWD\preview-test"; $env:MERCATOR_ARMY_STUDY='183'; $env:MERCATOR_PARITY_SIZE='640x360'
  Start-Process .\Release\Mercator.exe -ArgumentList "--eu4-map-ui <repo> `"<eu4 dir>`" <out>.bmp" -Wait
  ```
  The run writes `<out>.bmp.txt` (a study report) and capture images.
- **Extra study switches:**

  | Switch | What it does |
  |---|---|
  | `MERCATOR_ARMY_PANEL=1` | army panel captures |
  | `MERCATOR_DECLARE_STUDY=1` | declare war, peace, stability, merchant checks |
  | `MERCATOR_COUNTRY_DUMP=1` | writes `<out>-countries.tsv` and `<out>-estates.tsv` |
  | `MERCATOR_DLCS=<save>/meta` | uses a save's DLC list |
  | `MERCATOR_UNDECIDED_LOG=<file>` | lists start conditions that stay undecided |
  | `MERCATOR_WHY=TAG:estate_x` | traces one estate trigger |
| `MERCATOR_SEED=<n>` | moves every dice of the run (events, battles, the AI's per-country rolls); unset = the fixed 1444 game |
| `MERCATOR_EVENT_SEED` / `MERCATOR_BATTLE_SEED=<n>` | one dice only (override `MERCATOR_SEED`) |
| `MERCATOR_SERIAL_AI=1` | AI picks on one thread (the parallel picks give the same results; for checking) |

- **Comparison save:** an EU4 save at 1444.11.13 (`England1444_11_13.eu4`, unpacked: `gamestate`, `meta`) is the reference. It is two days into the game, so the AI has already acted, for example by seizing estate land. It was made with nearly every DLC, so compare with `MERCATOR_DLCS`.
- **Ghidra (headless, read only, via PowerShell, not Git Bash):**
  ```
  $env:GHIDRA_HEADLESS_MAXMEM='16G'; Set-Location C:\Users\user\Tools
  & .\ghidra_12.2_PUBLIC\support\analyzeHeadless.bat ghidra_work EU4 -process eu4.exe -noanalysis -readOnly -scriptPath ghidra_scripts -postScript <Script>.java <out file> <args...>
  ```
  - **Scripts:**
    - `TraceDefines.java <out> NAME...`: who reads a define;
    - `Decompile.java <out> addr...`;
    - `Callers.java <out> addr...`;
    - `StringRefs.java <out> <before> <after> str...`;
    - `ReadValues.java`, `RefsRange.java`.
  - **Defines:** addresses are in `C:\Users\user\Tools\ghidra_work\defines.txt`.
  - **Fixed point:** 1000 = 1.0.
  - **Data tables:** the project has no analysis, so pointer tables are not cross-referenced. Scan the raw exe for 8-byte pointers or RIP-relative `lea` instead. MSVC RTTI is stripped. The war goal vtables, for example, were found by scanning for a function's address.

## Where things live (`src/extension`)

- `eu4_preview_import.hpp`: start-date import (countries, estates, reforms, DLCs, start conditions).
- `eu4_preview_definitions.hpp`: script readers and the start-condition evaluator (`preview_start_condition`).
- `eu4_preview_history.hpp`: country and province history replay.
- `eu4_preview_economy.hpp`: tax, production, force limits, stability (`preview_set_stability`).
- `eu4_preview_military.hpp`: start armies and fleets.
- `eu4_preview_military_sim.hpp`: battles, sieges, upkeep, supply.
- `eu4_preview_trade.hpp`: the trade model.
- `eu4_preview_war.hpp`: war score (province cost, occupation, battles, ticking war goals), and `preview_enforce_peace`.
- `world_preview_ui_win.hpp`: UI bindings. `world_preview_win.cpp`: actions, the monthly tick, studies.
- `world_preview_catalog.hpp`: shared data.
- **Interface:** `assets/eu4-preview/campaign.gui`.
- **Docs:** read these first.
  - `docs/EU4_DECOMPILED_RULES.md` holds the rules traced so far and the open questions.
  - `docs/EU4_TRADE_FINDINGS.md` covers trade, estates and DLCs.
  - `docs/UI_AUDIT_FROM_EXE.md` is the UI audit.

## Done on 2026-11-30 (see the docs for details)

- Events: pulses, the event window with option tooltips, scripted effects and triggers, ruler titles.
- Start conditions: no undecided condition remains for an existing country. Estate types differ from the save for 1 country (SHY, AI state).
- Peace window: aggressive expansion (`FUN_1409a72e0`) and overextension (`FUN_1409a76d0`).
- Technology: cost (`FUN_140b6dc60`), research buttons, institutions at the start (feudalism matches all 665 countries).
- The eu4.exe modifier index table (646 modifiers) is in the Ghidra work folder as `modifier_index.txt`; `docs/EU4_DECOMPILED_RULES.md` ("Technology") says how it was built.

## Open work, roughly by value

1. **Peace consequences.** `preview_enforce_peace` transfers provinces at 100% war score, and truces are done (`FUN_140a6fd50`, `catalog.truces`). Still open:
   - the `AE_*` values for aggressive expansion;
   - the province demand cost is traced and done (`preview_peace_province_cost`). The `WARSCORE_COST_MODIFIER` (the demander's `province_warscore_cost` and `warscore_cost_vs_other_religion`) and `WARSCORE_COST_ADM_EFF` terms are ported (2026-12-09, `FUN_140a18540`). Its open terms: `ALLY_PEACE_COST_MULT` (gated by `FUN_140d894f0` on the owner's relation to the demander, not identified), coalition size, the province's `local_warscore_cost_modifier`, and the second × 0.8 gated by `FUN_14040d2b0`.

   Trace the peace-treaty code (start from readers of these defines) and add aggressive expansion, prestige and the diplomatic power cost. Also add EU4's full-annexation rule, and refresh the economy after provinces change hands; `compute_preview_economy` runs only at import today.
2. **Peace window and options.** Gold, subjugation, release and others; `interface/peaceview.gui` is the EU4 layout.
3. **Casus belli.** `preview_declare_war` takes the first type in `common/cb_types` order that the attacker holds (`preview_has_casus_belli`: granted ones, then `prerequisites_self` / `prerequisites`) and its war goal from `common/wargoal_types`; `fallback_wargoal` and the STABHIT_FROM_NO_CB hit only without one. Open: EU4's choice among several held types (the player's pick, the AI's best) instead of file order.
4. **Events:** stages 1 to 4 are done (see "Events" in `docs/EU4_DECOMPILED_RULES.md`). Still open: option effect tooltips, more effects (`add_opinion`, `add_province_modifier`, `random_owned_province`, `spawn_rebels`, `add_estate_loyalty`), province events, the other on_actions hooks (war, peace, monarch death), and placeholders such as `[Root.Monarch.GetTitle]`.
5. **Fleet upkeep per ship type.** With the right ship mix, the save shows light ships about 13% cheaper and heavy ships about 5% dearer than the traced `FUN_1403c6010` / `FUN_140348330` cost. Find the per-type term.
6. **Start fleets.** Sweden, Norway, Ming and a few others still differ. Two fields of `FUN_1402e8ed0` are unidentified: offset 0x1fc8 (< 10) and one province flag.
7. **Estates.**
   - The undated `change_estate_land_share` lines in 28 country histories are not applied. Their order relative to `DistributeDevelopmentToEstates` (`FUN_14040da10` / `FUN_14040e450`) is unknown.
   - Estate types differ from the save for 3 countries only: Ming (Eunuchs), the Ottomans (Janissaries) and SHY. Land shares still differ for about a third of estates.
8. **Naval war score units.** Mercator counts ships; confirm what EU4's battle record holds.

## Working style

Trace a rule, implement it with a comment that names the eu4.exe function and the defines, check it against the save or a study run, and record the result in the docs (what matches, what does not). Then commit. Report honestly: what was verified, what is approximate, and what is still open.

## Events: a design to build in stages

EU4 has 6,365 events in 370 files. 3,705 are `is_triggered_only` (fired by `common/on_actions` or other events); about 2,660 use `mean_time_to_happen`.

1. **Runtime triggers.** Extend `preview_start_condition` (eu4_preview_definitions.hpp) into an evaluator that reads the running catalog:
   - treasury, stability, prestige, war, owned provinces, religion, culture;
   - scopes: `owner`, `capital_scope`, `any_owned_province`, `FROM`/`ROOT`.

   It decides start-date facts today; keep its "undecided" result, and skip events whose trigger stays undecided.
2. **Effects.** Start with the common ones (`add_treasury`, `add_prestige`, `add_stability`, `add_adm_power`/dip/mil, `add_base_tax` …, `add_country_modifier` / `add_province_modifier` with duration, `set_country_flag`, `country_event`). Count the effects used in the events files to choose the order.
3. **Firing.**
   - MTTH: a monthly roll using EU4's MTTH modifiers.
   - on_actions: `on_monthly_pulse`, `on_bi_yearly_pulse`, peace and war hooks.
4. **The event window.** EU4's `interface/eventwindow.gui` (or similar): title, picture, description, options with effect tooltips. The AI picks options by `ai_chance`, and the AI is parked: use the first option or a fixed choice, and say so.

Verify against EU4 by firing specific events in a study and comparing effects with the files.

Frequency from the event files, to set the order:
- **Top effects:** `add_country_modifier` 1888, `add_prestige` 1519, `country_event` 1252, `set_country_flag` 1158 / `clr_country_flag` 888, `add_opinion` 1115, `add_province_modifier` 1015, `random_owned_province` 962, `add_adm_power` 893, `add_years_of_income` 826, `add_dip_power` 781, `spawn_rebels` 728, `add_stability` 689, `add_estate_loyalty` 678.
- **Effect control structures:** `if` / `else` / `limit`, `hidden_effect`, `custom_tooltip`.
- **Top triggers:** `tag` 2132, `has_country_flag` 2074, `has_dlc` 2067, `is_year` 1721, `religion` 1509, `has_country_modifier` 1221, `any_owned_province` 1040, `has_reform` 695, `exists` 613, `has_province_modifier` 576, `is_at_war` 351.

Flags and timed modifiers (country and province) are the first state to add, since many triggers and effects use them.
