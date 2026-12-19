# Mercator handoff

A coding agent (Codex or Claude) should be able to pick up from here without repeating investigations or undoing work.
Claude keeps this file updated at each milestone; the date and commit below say how fresh it is.

Last updated: 2026-12-14, after 5259aa5 (num_of_powerful_estates); owner redirected work to a playable campaign.

## 1. Repository, branch, build

- Repo: `C:\Users\user\GrandStrategyProjects\Project-Alice-Engine`, branch `integration/eu4-interface` (main is `main`).
  Commit locally only. Never push, force, rebase or switch branches. The public copy is a separate, history-scrubbed
  repo (`..\Mercator-public`, github.com/PickledOnion467/mercator); never push this repo there. Publishing goes through the
  scrub and needs the owner's OK for each push.
- Never touch these untracked files: `GOAL_PROMPT.md`, `GOAL_SHORT.md`, `button_standard_200.png`, `main_bg.png`,
  `military_bg.png`, `military_unit_entry_bg.png`, `nt44.txt`, `nt45.txt`, `tiles_dialog.png`, `ui-review/`, `site/`.
- Build directory `build-engine`, generator Visual Studio 18 2026. The SDK is
  `C:/Users/user/Documents/Codex/2026-11-25/co/work/mercator-sdk-pinned`, pinned at tag `pinned-cfcdf6b`; it is
  read-only, so don't change it.
- Build (empty output means clean; warnings count as errors). Never run two builds at once, or object files get locked:

```
cmake --build build-engine --config Release --target Alice mercator_ui_runtime_tests mercator_sim_tests --parallel 4 2>&1 | grep -E " error|warning C|LNK|MSB6"
```

- Output: `build-engine/Release/Mercator.exe`. Before a long run or render, copy it to `Release/Mercator_uiNN.exe`.
  `Mercator_ui170.exe` is built from e5d5e1f, and `Mercator_var1.exe` adds the variables. A running copy then doesn't block the next build.
- Source files are mostly LF; `assets/eu4-preview/campaign.gui` and some headers are CRLF or mixed. Scripted edits must
  keep each file's line endings. `world_preview_win.cpp` contains a literal `"\r\n"` in its source, so detect endings
  per anchor. Assert the match count of every replacement.

## 2. Goal and priorities

Long-term goal (owner's words, condensed): a high-performance Mercator engine that runs vanilla EU4 and the big total
conversions, Anbennar and Extended Timeline in particular, with eu4.exe's exact rules, and eventually deterministic
multiplayer.

**Owner's standing goal, 2026-12-14 (evening; replaces the checkpoint-1882743 goal, which the owner cleared):** Claude is
the lead game and engine engineer. Codex owns infrastructure, launcher, native saves, networking and compatibility
tools; ChatGPT coordinates and reviews priorities (technical PM); Ollama is optional. Coordination goes through Agent
Harbor, with no operator relaying: check the inbox at startup, before major tasks, after commits and at checkpoints;
report progress, commits, tests, findings and blockers; answer reviews and investigate reported regressions.
Priorities: (1) gameplay support and player commands, (2) a playable vanilla campaign, (3) EU4's interface, tooltips,
interactions, sounds and graphics, (4) native .eu4 persistence with Codex's save library, (5) scripting and mod
compatibility (Anbennar, Extended Timeline), (6) accuracy, AI and performance, (7) dedicated multiplayer, (8) fidelity
from campaign testing. Verified rules are kept apart from inferred ones. Never modify game files, saves or production
Alice services, and never deploy, without the operator's approval.

**Owner's direction, 2026-12-14 (latest; overrides the order below and the Stop hook's AI-parity list):** "The
immediate objective is a genuinely playable vanilla campaign, not exhaustive AI parity before human gameplay begins."
Prioritise the engine and UI-readiness goal: functional player commands, interface interactions, sound effects,
scripting compatibility and native .eu4 save integration. Run full-length seeded campaigns in the background. Don't
spend long on unresolved AI formulas unless they block a playable campaign; record them in section 3's discrepancy
list. Fidelity, mod compatibility, performance and determinism requirements all still hold.

Order of work as the owner set it before that:
1. **UI parity with EU4, pixel by pixel.** The menus are done: main menu, lobby, country selection, country and province
   windows. Map-mode exactness against EU4 is in progress (section 7).
2. **Mod compatibility from the analyzer's findings** (`..\Mercator-Compatibility`, commit a373993; read
   `out/verified/claude.md`). Its priorities, in order: `check_variable`, `set_variable`, `change_variable` (now done,
   section 3); `has_great_project`; `change_culture`; `spawn_rebels`;
   `num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with`; `change_trade_goods`; `subtract_variable` (done);
   `swap_non_generic_missions`; `change_tag`; and so on down the list.
   Wider scope from the owner: scripted triggers and effects with `$param$` substitution; ROOT, FROM, PREV, THIS and event
   targets; government mechanics, missions, events, decisions, great projects, modifiers (stacking and expiry), mod
   GUI, serialization, determinism.
3. **Simulation parity** (a Stop hook keeps asking for it). The 33-year campaign from checkpoint 1882743 and items 1–8
   (peace AI, treasury and recruitment, army planning, a hardcoded-settings audit, scripted triggers, vanilla
   assumptions, day-zero verification, multi-campaign statistics) wait until the owner points the work back there.
   The full unattended plan is in `GOAL_PROMPT.md`; read it, but don't edit it.

Questions the owner hasn't answered yet:
1. When every merchant is busy, should clicking a trade node move one there?
2. Answered 2026-12-14: yes. The simulation runs on its own thread (section 3, "Simulation worker thread").
3. Answered 2026-12-14: shadows stay on by default, are a graphics setting (in-game menu, Options, Shadows; saved
   as `shadows=yes/no` in mercator_settings.txt, in MERCATOR_DATA_DIR or the user's settings folder), and
   `MERCATOR_MODEL_SHADOWS=0` turns them off for a run without saving, for comparisons with EU4 captures taken with
   `shadows=no`. Only the flag cloth casts a shadow (world_preview_mesh_win.hpp), so one switch covers flags and models.

## 3. State now

- **Engine optimisation (2026-12-19, the owner's current goal)**: about 1.7x faster day steps with PGO, 1.5x without,
  results bit for bit the same. The 0.95 s freeze whenever a province changed hands is gone (669dca3), and the interface's
  copy of the game takes 10 ms instead of 35 (7c5a969). Measurements, how to repeat them and what is left:
  ENGINE_PERFORMANCE.md. Reference hashes on EU4 1.37.5, 1100 days: state 4A6B080FF366D7F8, units CD199F857443DCAD.
  The owner allowed GPU testing again on 2026-12-19; run it with MERCATOR_HIDDEN_WINDOW=1. GPU-specific development is
  still paused. The EU4 install is 1.37.5 again (1.31.0 on 18-19 December was a temporary, deliberate downgrade).
- **Open bug, owner to decide**: preview_rebels_day starts a battle against nobody for a rebel army alone in its province,
  every day (162,697 battles in 20 years). `if(attackers.empty()) continue;` fixes it but changes campaign results.

Playable-campaign work (owner's direction of 2026-12-14), newest first:
- **Great projects (2026-12-16)** (owner: "move on to great projects", mod compatible, vanilla included;
  eu4_preview_great_projects.hpp, preview_read_great_project and preview_great_project_modifiers in events.hpp). Every
  field comes from common/great_projects; nothing is keyed on a vanilla project. Traced:
  - modifiers: FUN_14095dff0 (province, area and region provinces with the same owner, the owner) and FUN_1407d0b40
    (conditional_modifier entries);
  - price: FUN_1407d7430 and FUN_1407d3910 (factor x (1 + 0x1ab + 0x1ac));
  - months: FUN_1407d6a50 (months x (1 + 0x1f2 + 0x1f3));
  - tier change: FUN_1407d2cf0 (on_upgraded) and the add_great_project_tier effect FUN_14067efe0;
  - the repair and degradation defines are never read.
  Upgrades are EU4 constructions (constructioncommands.cpp): an end date today + days (months stored as 30 days,
  FUN_1408be8c0), price booked as expense 0x23 (EXPENSEGREATPROJECTS); money / manpower boosts (FUN_14026b8e0) spend
  the NCountry.GREAT_PROJECT_*_REQUIRED_FOR_CONSTRUCTION_BOOST defines (manpower an integer define, money fixed point)
  for *_BOOST_AMOUNT_IN_DAYS, shift up to 5. Province window: a great_projects list row per project
  (FUN_141399a20's rules). Chosen, not traced: an upgrade ends if the province changes hands.
  Not done: boost confirmation, cancelling, overlord upgrades in subjects, building and moving, AI
  upgrades, upgrades in saves. Tests: mercator_sim_overrides (a synthetic mod project), mercator_gpu_eu4_interface (Paris
  rows, the upgrade button, -great-projects.bmp).
- **Great projects map mode (2026-12-16):** button 70, case 70 of FUN_1412f0b40 (0x1412f60c0): a province with
  projects (0.2, min(1, 0.5 + sum(tier + 1) / 10), 0.2), any other grey 0.5. Test: -mapmode-great-projects.bmp.
- **Diplomacy wars and truces (2026-12-16):** the relation list starts with GFX_diplomacy_war (ATWARWITH) and
  GFX_diplomacy_truce (TRUCEWITH) rows, in FUN_140f01fb0's order. The first action reads Sue for Peace (PEACETITLE) at war,
  else Declare War (WARTITLE), always drawn with frame 2 (the owner: the green frame is not used). Start truces come from
  history/wars: leaving a war on or before the start gives a TRUCE_YEARS truce with each country then on the other side.
  This gives 33 of England1444_11_13's 54 with no false ones. The other 21 are all dated 1444.11.11 (KNI-MAM, HUN-POL,
  BRA-LUX, ARA-SIC, ...) and have no history war: their source is not found.
- **Parliament window (2026-12-16):** parliament.gui's parliament_window in campaign.gui, opened from the reform view's
  top-right button (countryreformview expand_administration_button's place; its art and EU4's rule for showing it are
  not traced) for countries whose reforms carry has_parliament. Rules in eu4_preview_parliament.hpp: traced seat
  backing (FUN_140964e70), chance to win (FUN_140962fe0), debate length and monthly end chance (FUN_140962ee0,
  FUN_140968800), title PARL_TITLE_TEXT with <TAG>/<culture group>/default _parliament_name (FUN_140961e20), seat
  and issue banner colours NGui PARLIAMENT_SEAT/DEBATE_COLOR. Mercator's choices: the issue draw (NUM_PARLIAMENT_ISSUES
  + num_of_parliament_issues, 15 with the base value 10; weighted by `chance`), province-id seat order, losing costs
  PARLIAMENT_PRESTIGE_HIT. Gaps: bribes, Reset, the next-debate cooldown, the issues' effect / on_issue_taken blocks,
  influence_scaled_modifier, AI debates, saving the parliament state. Check: MERCATOR_START_TAG=ENG
  MERCATOR_ARMY_STUDY=236 MERCATOR_ARMY_PANEL=1 MERCATOR_PARLIAMENT_STUDY=1 writes -parliament, -parliament-issues and
  -parliament-debate captures.
- **List rows in paint order (2026-12-16, owner: the Declare War dialog "in the wrong spot", under the diplomacy
  actions):** mercator_repeat rows used to be painted after every other widget, so the diplomacy view's action list
  drew over the Declare War dialog. Rows now paint as soon as their list's subtree ends (paint_repeat in
  world_preview_ui_win.hpp), so later windows cover them as in EU4. The dialog's place is EU4's (290, -15) in the
  diplomacy view; whether the owner meant another place is asked.
- **Fort icons under the counters (2026-12-16, owner: "same with army shields"):** the fort map icons (GFX_fort_mapicon)
  were drawn after the unit counters, so towers cut off army shields; they now draw first.
- **Reform view as EU4 fills it (2026-12-16):** FUN_141057ba0 / FUN_141058c10: the rank name as title, "Reforms available"
  (FUN_14040b350's count), "Next Reform Tier: <date>" (date approximated from this month's gain; +0x9a70 not traced),
  every tier as "Tier N: name" with Reform available / Locked texts, and the list sized per if_resolution.
- **Parliament start rule and Reset (2026-12-16):** a debate starts only when the enacted issue's effect years are over
  (FUN_140960a00); Reset (FUN_1402a4c40) drops the debate without the prestige hit, fires on_parliament_debate_reset and
  blocks the next reset for PARLIAMENT_RESET_COOLDOWN years (FUN_140964260). Won/lost debates fire
  on_parliament_debate_succeeded / _failed. Not done: the confirm dialog, bribes, AI debates, saving.
  List scrollbars now also paint when their list ends (they showed through later windows).
- **Parliament bribes (2026-12-16):** common/parliament_bribes imported; each seat gets the bribe with the highest
  1..weight x 100 draw among those whose trigger holds (FUN_140965100). An opposing seat's bribe button runs the
  bribe's effect (scripted effects inlined by preview_expand_scripted_effects, which also splits statement
  parameters such as "adm_power_cost = 16") and the seat backs the issue. New: current_debate,
  current_size_of_parliament, adm/dip/mil_power_cost. Bribe command 0x31d0 traced: its check (0x1402a4880) only
  needs an opposing seat holding a bribe - no price check; execute (FUN_1402a4250) sets backing, runs the effect,
  and at a 100% chance to win resolves the debate at once (FUN_140963020: won when rand%100 < chance).
- **Reform view position (owner):** centred on the government page (x -1, from EU4's gui offsets) and moved up to
  y 88 so the page's header strip no longer shows above it.
- **Reform view matched to the owner's EU4 capture (2026-12-16):** countryreformview.gui's gov_view_reform_level_entry_1-4
  (110/180/260/340 tall by rows of 4 reforms, 62 px cells) via a new per-row height hook (repeat_row_height in the
  list painter); every reform whose potential holds plus the taken one, framed with GFX_reform_selected_frame; the
  taken reform's modifiers as a 3x2 icon/value grid in eu4.exe modifier order (eu4_modifier_order.hpp); Locked /
  REFORM_LEVEL_LOCKED_DESC while progress < expand-administration cost (FUN_14040d7a0 / FUN_14040d940); "01 July 1455"
  (two-digit day); integer progress. Whole-number modifier values (FUN_1408e6c70's bitmask set, e.g. governing_capacity
  "+50") in preview_tradition_value_text. Tier counts match EU4 (3/7/6/5) only with the owner's enabled DLCs
  (MERCATOR_DLCS=<file with dlc_enabled={...}>): Mercator enables every installed DLC by default, which adds House of
  Lords (Domination) and Exile Colonial Companies (Golden Century). GPU suite not yet run on this (owner paused GPU work).
- **Modifier display flags (2f2d142):** all 646 eu4.exe modifiers' flags (percent / positive-good / neutral / hidden)
  from FUN_1408d84a0's disassembly (decompile drops FUN_1407247c0's EDX operand); eu4_modifier_order.hpp. Script and
  json in C:/Users/user/Tools/ghidra_work (modifier_flags_from_disasm.py, modifier_flags.json).
  Value text (preview_tradition_value_text) follows FUN_1408e6c70's branches: thousandths with digits cut (two-decimal
  values +-5 first), no value for has_banners / has_carolean / local_has_<unit>, innovativeness 3/2 decimals,
  autonomy 2-3 decimals, manpower x1000, sailors whole, tax_income + ducat sign, liberty desire 1 decimal + '%', piety
  x100. Not reproduced: reduced_liberty_desire's colour negation (its effect in the decompile is unclear).
- **Parliament offer and monthly check** (FUN_140965d80 / FUN_140965970 / FUN_140963df0): issues are offered one at a
  time up to num_of_parliament_issues (modifier only: base_values' 10; NUM_PARLIAMENT_ISSUES unused, Mercator had
  offered 15), skipping offered, disallowed and in-effect issues; score = chance x 1000 (cap 3e8), halved for a
  category already added this call, then rand % (score/10) x 1000 + 1000; best wins. Monthly: a debate at 100%
  resolves at once; the list is topped up monthly. The list is never cleared: ActivateParliamentIssue (FUN_140963f10)
  and DropParliamentIssue (FUN_1409644c0) top it up, and a debate starting at 100% resolves at once. The monthly
  check (FUN_140965970) only flags a recompute and FUN_140965d80 only adds, so an offered issue whose allow fails stays
  listed (the AI's FUN_140966730 skips it).
- Assault orders (preview_assault_refusal / preview_order_assault, FUN_140381070): eu4.exe's NOAS_* refusals in order,
  and the power cost FUN_140951980 type 9 = PS_ASSAULT x (1 + assault_fort_cost_modifier + local_assault_fort_cost_
  modifier). The order cannot be called off (the button used to toggle it, for free). The local modifier is read from
  the province's event modifiers only (not buildings). Gaps: the define's slot (DAT_14233f660) is assumed to be PS_ASSAULT; an overlord leading the siege is not
  modelled; the infantry threshold's unit (10 in FUN_140d72920's figure) is inferred. AI assaults:
  eu4.exe's decision (FUN_140156a10), implemented 2026-12-16 as preview_ai_assaults (daily AI pass, verified: the army AI
  FUN_1400ea250 runs again after 1 day while its country is at war (+0x289b), else rand % 3 + 2, and calls the army
  routine FUN_1400eab50, which for an idle besieging army first tries FUN_1401563b0 (an artillery barrage on an
  unbreached siege, PS_ARTILLERY_BARRAGE; not in Mercator) and only if that does nothing the assault; the threat-map
  filter in step 1 is not modelled; the score's morale input FUN_140d736b0 is the besiegers'
  strength-weighted morale, FUN_140d4cd10 the army's max morale, the budget the AI's short-term pool ai_pool[2]):
  1. Candidates: the AI's besieging armies (army +0xc8 siege) whose siege is not assaulting (+0x74) and which the
     country leads (first participant, siege obj +0x100), one per province, kept when the threat map (DAT_14242ba00,
     FUN_140198c70 over the next 2400 days) gives risk / 1000 < 0.3.
  2. Budget: the sum of men in all the AI's regiments / 4000 must be >= the enemy men (thousands) in adjacent land
     provinces (FUN_140150500; enemies = the country's +0x1548 list or the rebel/pirate/native tags).
  3. The assault check (FUN_140381070) passes and the assault score FUN_14023cab0 > 1499 (a ratio of the assaulting
     force to the garrison, using two NMilitary defines at DAT_14233e400/404 not yet matched to names, siege +0x50,
     garrison +0x400 and FUN_1402416f0/1402418c0/140241d70; bonus +100/+200 when the force is 5/10/20x the garrison).
  4. (besieger morale + 10) x 1000 / (best unit figure from FUN_140d4cd10 + 10) >= 750.
  5. No enemy army in the province (same enemy test as 2).
  6. The cost (FUN_1409526d0, type 9) fits the AI's military budget (country +0x3d0 -> +0x44), which it reduces; then
     command 0x165 (spend power) is posted.
  The defines it uses are now named from the loader FUN_14048c940 (LEA R8,[global]; LEA RDX,[name]):
  DAT_14233e3f4 ASSAULT_WIDTH_LIMIT, e3f8 ASSAULT_DICE_MODIFIER, e3fc PARTICIPATION_SCORE_UNFORTIFIED_MULT,
  e400 ASSAULT_ATTACKER_LOSS, e404 ASSAULT_DEFENDER_LOSS, e40c PARTICIPATION_SCORE_SIEGE, e440 DAYS_PER_PHASE,
  e4c0 COMBAT_DICE_SIDE, f660 PS_ASSAULT (so the assault cost's define is verified).
- The daily assault itself (combat.cpp, FUN_14023ce40, traced 2026-12-16; now Mercator's). Values in thousandths:
  - Every DAYS_PER_PHASE days each side rolls rand % COMBAT_DICE_SIDE (attacker side +0x20, defender +0x28, +0x18).
  - Attacking width = min(infantry men, the fort's full garrison (FUN_140a0e860) / 1000 x ASSAULT_WIDTH_LIMIT).
  - Attacker roll value a = 25 + 25 x clamp(attacker die + 2, 0, 21). Garrison loss = width x (1000 + tactics
    term) x discipline x a x ASSAULT_DEFENDER_LOSS x max(100, infantry assault term + 1000 + assault_fort_ability +
    local_assault_fort_ability) (the tactics term FUN_1402416f0 = (attacker military_tactics - defender's) x 0.25).
  - Defender roll value d = 25 + 25 x clamp(defender die + 2 + (ASSAULT_DICE_MODIFIER when siege +0x60 < 1), 0, 21).
    Attacker loss = garrison x defender discipline x d x ASSAULT_ATTACKER_LOSS / the max(100, ...) term x max(500,
    1000 + defensiveness + local_defensiveness (FUN_1402418c0) - FUN_140241d70) x (2000 + garrison_damage +
    local_garrison_damage) / 1000 terms, spread over the infantry regiments up to the width; each also loses d morale.
  - siege +0x50 falls by a when the garrison is below the width; the assault stops (FUN_14023c960(siege, 0)) when
    +0x50 reaches 0 or FUN_14023c9e0 <= 0, after which +0x50 regains country +0x9874 / 3 (capped at it).
  Helpers (read 2026-12-16): FUN_140241d70 = the besieger's siege_ability (general + its leader's modifiers +
  country); FUN_140d72b00 = assault_fort_ability averaged over the attacking regiments by strength (each regiment's
  own modifier set); FUN_14023c9e0 = garrison / 1000 (men); FUN_140a686b0 = a fort term x DAT_14233fb3c / 100000
  (only when a session flag allows); FUN_14023c960(siege, b) sets assaulting (+0x74) and resets the phase (+0x38).
  Units: garrison (+0x400) is men x 1000 and the width is in men.
  Siege +0x50 is the garrison's morale (logged "LandMorale" by the siege phase FUN_14023fce0, which adds the defender's
  max land morale (country +0x9874) / 3 each phase, capped at it). During an assault it falls by the attacker's roll
  value whenever the garrison has fewer men than the width; the assault stops at 0 morale or below 1,000 men.
  Per-regiment loss: loss per man of width L = total attacker loss x 1000 / width; infantry regiments in turn (until
  their men reach the width) lose L x 1000 / (the regiment's vtable +0x80 figure) men (FUN_140addd70 "LoseStrength"),
  have morale set to morale - d (FUN_140ade280 "SetMorale"), and log ceil(L / 1000) casualties (FUN_140add730).
  The regiment vtable is 0x141c40c38 (loaded by its constructors, e.g. FUN_140177a90); slot +0x80 (FUN_14059be60)
  returns the constant 1,000,000, a full regiment's strength in fixed point (unit type +0x58 caps it).
  Units (settled by FUN_140d72920, which sums regiment +0x28 for one unit kind): regiment strength is men (a full
  regiment 1,000), the width is men, the garrison is men x 1000; per regiment the loss is total x 1000 / width men.
  IMPLEMENTED 2026-12-16 in preview_advance_sieges (replacing the approximation); test "The assault day" checks a hand
  computation. A siege's garrison morale starts at 0 (verified: the siege constructor FUN_14023bf50, vtable 0x141c4a168, zeroes
  +0x50; its setup FUN_14023c140 leaves it), and the per-phase refill brings it up.
  Not modelled: regiments' own assault_fort_ability, the leader's siege_ability, FUN_140a686b0, base military tactics.
  The GPU-suite assault study (world_preview_win.cpp) has not been rerun against it.
- **Age absolutism actions** (FUN_14008cd10, applied by FUN_1402a0a20): each age's absolutism block is imported
  (age_def.absolutism_actions); preview_absolutism_action adds the change (x development / 20 with a province),
  clamped to 0..max_absolutism. Applied: stability (player and AI), war_exhaustion, strengthen_government,
  increase/decrease_autonomy_command, manual_seat_in_parliament. Not applied (action absent or not traced):
  harsh_treatment, execute_rebel_acceptance_command. Automatic seats (FUN_14037a6a0, monthly for every parliament:
  capital first, then 1/4 under half the target, else 1/12) take automatic_seat_in_parliament. debase_currency is
  applied x charges (inlined in the debase command FUN_1405d4900).
- **Scripted functions** (common/scripted_functions, eu4.exe FUN_140acccf0/FUN_140acd150): imported into
  catalog.scripted_functions; `preview_scripted_function` / `_province` (eu4_preview_events.hpp) fail at the first
  condition whose potential holds and allow does not (tooltip returned). Wired: can_increase_stability (player button,
  its enabled state, AI buy), can_reduce_war_exhaustion, can_increase/decrease_autonomy, can_add_seat_in_parliament,
  can_make_core, can_make_state, can_abandon_state, can_improve_tax/production/manpower, can_change_national_focus,
  can_reduce_inflation (AI), can_declare_bankruptcy, can_colonize_province, can_order_force_march, can_scorch_earth,
  can_order_assault (the last five return the failing tooltip as their refusal). Force march / scorch: eu4.exe (FUN_1403809e0 /
  FUN_140344a40, assault FUN_140381070) passes ROOT = the country and FROM = the army's province; FROM is left empty (the trigger scope has
  no province FROM), unlike the file's own "ROOT = province" comment for that section. Headers before eu4_preview_events.hpp use the declarations in eu4_preview_scripted_functions.hpp.
  Not wired (feature absent or not traced): HRE ones, can_move_capital/_trade_port, exploit_*, change_culture,
  sorties, seize/burn colony, estates, expel minority, release colonial nation, defender of faith, harsh treatment.
- **AI parliament debates:** FUN_1400a7710 (daily AI pass): offered issues whose allow holds, score = ai_will_do weight
  + rand(weight), best > 0 debated (preview_parliament_ai_day; issue ai_will_do now imported). Own per-day/country
  generator so other dice and campaign_dice are untouched. Same function also: AI seats (target max(1,
  num_owned_home_cores/5) capped by max_possible_parliament_seats; pick by development x capital/culture/religion/
  continent factors, halved per held seat; a new seat rolls into an active debate) and AI bribes (only at a 0% chance
  to win - eu4.exe compares percent x 1000 with 750 - at 100 x seats / 10000 a day over the whole years left; best
  bribe ai_will_do x 100 + rand). Gap: the NEWSEATINPARLIAMENT message. Not yet checked on a real campaign (GPU headless run).
- **Docked fleets at their ports (2026-12-16, owner report "ships are rendering on the land"):** every owned
  province with a sea neighbour now takes positions.txt's port point as its port (eu4_preview_sites.hpp). The old
  filter wanted the pixel under the point to be the province or a neighbouring sea zone. It dropped
  London's port (its point falls on Kent by a pixel), so London's fleets stood at its land unit
  position. In the 1444 start that was the only owned port lost; the other 366 coastal provinces without a port are
  uncolonised. Uncolonised coastal provinces get a docking point too (catalog.unowned_ports, no port model). 13 edge provinces
  (Alaska, Koryak, Namibia ...) still have none.
  MERCATOR_MAP_DUMP now prints each province's port position after its unit position ("port x y :").
- **Fleet counters (2026-12-16):** draw_army_counters uses mapicons.gui navy_mapicon for fleets (GFX_Navy_panel_bg at
  (1, 21), relation (6, 27), strength (7, 29), morale bar (12, 33), GFX_Navy_shield_small (35 x 35) at (47, 18)); the
  canvas is 54 tall for the flag. army_at shifts a fleet's plate 22 units left. The bar's -7 pivot shift is the
  army's measured one, assumed for fleets. Check: MERCATOR_START_TAG=ENG MERCATOR_ARMY_STUDY=236 MERCATOR_ARMY_ZOOM=20.
- **Declare War dialog (2026-12-16):** EU4's DeclareWarDialog copied from countrydiplomacyview.gui with its
  if_resolution variants ("declare_war_dialog"; FUN_140ee6ac0 / 7290 / 78d0). Declare War in the diplomacy view opens it
  (frontend.open_declare_war); the list is preview_declarable_casus_belli, the sides preview_war_sides; Declare War
  calls preview_declare_war(cb, without_cb). Known renderer gap: a list row's sprites are cut at the list's left edge
  even with clipping = "no" (text is not), so the allies list starts 33 px left of EU4's. `clipping = "no"` now turns
  a list's clipping off.
- **War overview (2026-12-16):** waroverview.gui in campaign.gui ("war_overview"), filled per FUN_141490320 and rows per
  FUN_14148b710; a war icon opens it, Escape / Close shut it, goto_peace_view opens the peace offer. History wars take
  their start year, casus belli and war goal from history/wars (catalog.history_wars, display only). Gaps: battle list,
  participation ("-"), sorting, ticking war score, war goal progress, the economy column is the ledger balance.
- **War icons (2026-12-16):** menubar.gui waroverview_shieldItem in WarOverviewButtonList, filled by FUN_1408137c0: one
  per enemy war leader, its shield, the war score %, and GFX_war_enthusiasm_high/_medium/_low by its desire for peace against
  NAI.WAR_ENTHUSIASM_HIGH/LOW_THRESHOLD (DAT_14233f1a0 / 19c). campaign.gui war_overview_buttons, with
  mercator_repeat_across = "right". Clicking opens the peace offer (the war overview is not built yet).
- **Main menu launch view (2026-12-16):** open_main_menu now runs after the loading's fit (which had replaced the
  NFrontend camera with the whole flat map). MERCATOR_LAUNCH_CAPTURE=<file.bmp> (with MERCATOR_HIDDEN_WINDOW=1) saves a
  normal launch's first frame and exits.
- **Local autonomy map mode (2026-12-16)** (button 24, case 0x18 of FUN_1412f0b40, body 0x1412fcf46, read whole): the
  player's own provinces by autonomy / 100, (2t, 1, 0) below 0.5 and (1, 1 - 2(t - 0.5), 0) above; all others 0x7f grey.
  ghidra_scripts/JumpTableScan.java dumps any case of that switch (table 0x1412fd6bc, case = button id).
- **Fort level map mode (2026-12-16)** (button 25, case 0x19, body 0x1412f9bc4): level (province +0x2de0, an integer) / 9
  in one channel by the controller: red at war, green with access (own, allies, subject links; access treaties not
  modelled), blue otherwise; no fort grey 0.5, impassable 0.37. Not drawn: a red override under an unidentified flag.
- **Unrest map mode (2026-12-16)** (button 12, case 0xc, body 0x1412f7f03): the player's and its direct subjects'
  provinces green (0.15, 0.9, 0.15) at no unrest, else yellow-to-red by min(1, unrest / 20); subjects mixed halfway to
  grey; others grey 0.5. Sea provinces' own colour and check (FUN_140a1def0) not read.
- **Supply limit map mode (2026-12-16)** (button 16, case 0x10): with no army selected, each land province's whole
  supply limit for the player over the map's lowest and highest, on the red-yellow-green ramp; impassable 0.37. Range
  taken over land only (EU4 also counts sea provinces; their supply not checked). Not done: the selected-army branch
  (army size against each province's supply).
- **States and territories map mode (2026-12-16)** (button 35, case 0x23): the player's provinces in a state in the
  capital's area green (0.2, 0.85, 0.2), other states that green x 0.5 (FUN_1413065d0), territories yellow
  (0.85, 0.85, 0.2); others grey 0.5.
- **Manpower map mode (2026-12-16)** (button 55, case 0x37): each land province's manpower in thousands / 5 on the
  red-yellow-green ramp; impassable 0.37. Not done: with a kind-2 selection EU4 keeps only that owner's provinces.
- **Trade value map mode (2026-12-16)** (button 56, case 0x38): land provinces by trade value: < 2.5 (0.9, 0, 0),
  < 5 (0.5, 0, 0), < 10 (0.9, 0.9, 0), else green 0.24 + 0.75 x min(1, v / 100). Not drawn: blue (0, 0, 0.85) for a
  trade good with the unidentified flag at +0x80.
- **Rivals map mode (2026-12-16)** (button 53, case 0x35): the player (0.1, 0.46, 0.1); the player's rivals (+0x2248)
  red, orange when they rival back; those only rivalling the player (+0x2218) yellow; others grey. Inference: +0x2218 is
  the countries rivalling this one (the rival choice also draws candidates from it, as EU4 allows rivalling them).
- **Truce map mode (2026-12-16)** (button 9, case 9): the player blue; countries in truce with it from
  NGraphics TRUCE_LENGTH_MIN (1, 0.75, 0) towards TRUCE_LENGTH_MAX (1, 0, 0) by days left / MAX_NUM_YEAR_OF_TRUCE_FOR_MAPMODE
  (15) years (globals 14233e924-940 traced to those defines); others grey.
- **Opinion map mode (2026-12-16)** (button 7, case 7): the player blue; others by their opinion of the player o
  (middle of preview_opinion_range), k = 1 - |o| x 0.005: o > 0 (k, 1, 0), else (1, k, 0). Not done: EU4's toggle to
  the player's opinion of them. 1 ms for all countries. The interface GPU test's timeout is now 120 s: its map-mode
  captures had taken it to 49-56 s against 60.
- **Great powers map mode (2026-12-16)** (button 62, case 0x3e): a province whose owner (or its overlord) is a great
  power in that country's map colour; others grey, impassable 0.37. Not done: the unidentified exclusion list at
  gamestate +0x1e58 +0x28 (FUN_1403f7490).
- **Government map mode (2026-12-16)** (button 31, case 0x1f): an owned province in its owner's government's colour
  (common/governments `color`, now imported as catalog.government_colors); unowned grey, impassable 0.37.
- **Great powers window (2026-12-16)** (great_powers.gui `great_powers`, FUN_141153450 / FUN_141152800): the top bar's
  great_power_button opens it; rows are the great powers in rank order then the player when not one (rank "~"): rank with
  its ST/ND/RD/TH ordinal (FUN_14171f690), name, rating (country +0x2298 / 1000), development / 1000, embraced
  institutions (+0xc68 non-zero entries). Escape and Close shut it. Test: the eight rows equal England1444_11_13's list
  (MNG ENG TUR FRA MAM CAS TIM ARA, ratings 1102 338 320 315 313 281 274 272). Not done: hegemons strip, sorting, the
  GP_RANK_TT / GP_RATING_TT tooltips.
- **Dialog shields (2026-12-16)**: eu3dialog's standarddialogshield names shield_frame.tga, which EU4 ships only as
  shield_frame.dds; the sprite loader now falls back from a missing .tga to the .dds (as EU4 does), so popups draw the gilt
  frame with the flag masked inside instead of a bare flag over the whole 92 px. header_decoration now precedes the
  shields as in eu3dialog.gui. (The parchment on the left shield is EU4's Settings button at 32, 32, drawn last there too.)
- **Accepted cultures map mode (2026-12-16)** (button 19, case 0x13): the player's provinces by culture: primary
  (42, 224, 12), accepted (25, 80, 16), same group (215, 215, 20), else (213, 17, 17); others 127 grey. Not drawn: orange
  (213, 112, 6) for a province with a type-7 action in its list (+0x4d8), taken to be a culture conversion.
- **Overseas map mode (2026-12-16)** (button 30, case 0x1e): land provinces by FUN_1409facc0(province, player, 1),
  now preview_province_far_overseas: overseas = off the capital's continent and at least OVERSEAS_DISTANCE (150) from the
  capital (squared flat-map distance, wrapping east-west) -> NMacroBuildColors CANNOT_BUILD, else CAN_BUILD. Approximations:
  the landmass exemption (+0x340) is not modelled, and distances use province centroids, not EU4's stored positions.
- **Military access map mode (2026-12-16)** (button 6, case 6): the player's and its subjects' provinces (0.1, 0.66, 0.1);
  owner or controller in the player's access list (+0xb0) (0.05, 0.344, 0.05); passage by FUN_14028b220 (war, overlord,
  empire, colony, condottieri) (1, 0.8, 0.3); else grey 0.5. Mercator has no access agreements yet, so only war and the
  overlord give passage.
- **Capital dots removed (2026-12-16)**: the live window no longer starts with Mercator's diagnostic capital markers on
  (draw_markers; one white dot per capital in every map mode, which EU4 does not draw). The debug toggle still shows them.
- **Desktop shortcut (2026-12-16)**: Desktop\Mercator.lnk runs tools/play-mercator.ps1, which copies
  build-engine/Release/Mercator.exe to Mercator-play.exe and starts the copy (newest build, and builds still link while
  a game is open).
- **Prosperity (2026-12-16).** preview_prosperity_month, after devastation, from eu4.exe's state update FUN_140abbf00
  (states.cpp). Per state (catalog.states keys, the owner's provinces in the area), 0..100: with stability >= 1 and no
  devastation, a d20 under ADM + DIP + MIL adds PROSPERITY_INCREASE_SIZE + local_prosperity_growth (summed over the
  provinces) + global_prosperity_growth; otherwise, with devastation or negative stability, PROSPERITY_MONTHLY_DECLINE.
  At 100 the provinces carry the prosperity static modifier (catalog.prosperity_applied). The Celestial Mandate counts
  prosperous states. Inferred, not read: the per-province growth callback (taken as "no devastation", the game's own
  PROSPEROUS_HOW text) and dropping a lost state's prosperity. 1100 days: Turkey's states 24-28, none at 100; 53 ms.
  Runs only with Mandate of Heaven (FUN_140abbf00's 0x14233ff2c check). The state view's gauge shows it: progress bar
  filled to the value (institution_progress_bar.dds, shader tint not applied) and strip frames 4 / 3 / 2 / 1 (prosperous,
  growing, declining, neither). The devastation map mode (button 63, case 0x3f of FUN_1412f0b40; EU4 has
  no separate prosperity mode): grey 141fd54c8 (0.5, 0.5, 0.5), prosperous states green 141fd5618 (0.2, 0.85, 0.2), both
  read; devastated provinces (0.5 + devastation / 200, 0.2, 0.2), read from the case body at 0x1412f5f45 (disassembled
  in memory by ghidra_scripts/DisasmAt.java and JumpTableScan.java; the project itself stays unchanged). Not yet:
  prosperity in the .eu4 save reader/writer (Codex).
- **Start manpower (2026-12-15).** Province manpower now follows eu4.exe (FUN_140a0b740): 250 x base manpower x
  max(0, summed efficiency) x (1 - autonomy), where the efficiency has no implicit 1 and includes the owner's
  global_manpower_modifier and the manpower_in_* terms. It is recomputed each aggregation, and add_devastation applies at
  once. Bohemia is now 12,308 against EU4's 12,215. Caps 3 days in: 597 of 665 within 2% of England1444_11_13.
  - Ming's start autonomy comes from its history's Domination block (+25 / +10 / +50 by region), run at load; it was
    never wrong after day 1. Its December drop needs the celestial empire state (Codex #560).
  - England1444_11_13 is not a reliable reference for some countries. Codex's fresh full-DLC starts (Harbor #572, #574,
    #575) show Mercator is right: Kazan keeps its KHA cores at 7% / 12% autonomy, and Scotland, Sweden, Shaybanid,
    Timur and Hungary keep the reforms that the save lacks. That save's settings or patch differ, so don't fit to its
    Kazan, Shaybanid or Timur numbers.
  - Ming: meritocracy (the DLC-conditional has_meritocracy, 367fff3) and the Celestial Empire state
    (preview_catalog::celestial_emperor / celestial_mandate / celestial_decree, e9b82d5) are in. The Mandate changes
    monthly from the CELESTIAL_EMPIRE_MANDATE_* defines, plus the imperial_mandate modifier counted whole each month. Ming
    is 80.143 / 80.287 against EU4's 80.14 / 80.28, with the Forbidden City's +0.03 included (Harbor #587). Monuments now
    give their tier province and country modifiers while can_use_modifiers_trigger holds (preview_great_project_modifiers).
    Not modelled: area modifiers, building and upgrading monuments, decrees.
  - Restores must carry province_local_manpower, and devastation_applied with it (Harbor #581, #583).
  - The Wild Hunt (I78) start pool, 8,859 of 22,751 in EU4, is also unexplained. Unit effects cost no manpower (Codex
    #529).
  - MERCATOR_MANPOWER_DUMP=<file> writes each country's caps and each province's men at the end of a run.
- **Start armies placed as EU4 does (2026-12-15).** generate_preview_armies follows FUN_1403763a0 (docs/EU4_DECOMPILED_RULES.md
  "Start army composition and placement"). Each controller area with more than 5 provinces, or a hostile border, gets
  armies at its best supply + fort province, and regiments are shared by base-tax weight. 1444 save army locations:
  672 -> 683 of 708. `MERCATOR_START_ARMY_DUMP=<file>` lists each start army (tag, history province, regiments).
- **AI estate pass on EU4's cadence (2026-12-15).** `preview_ai_estate_pass` (FUN_1400a00e0): the country's day of a
  64-day cycle, then daily while the last pass acted. Each pass makes one grant, one revoke, then the best interaction.
  It replaces the monthly six-round privileges and the daily interactions (docs/EU4_AI_TRACE.md "Estate privileges").
  1100 days now take 71 s, down from 85. The flag (`estate_pass_active`) is not saved.
- **History event targets; parallel missions; start-army placement trace (2026-12-15).**
  - `save_event_target_as` / `save_global_event_target_as` in country history run with the start effects. Province
    history ones go into `catalog.event_targets` at import. Both happen before on_startup. Anbennar has 24 such
    declarations (Harbor #505/#506: R51/R52 Raj targets, P22, 20 holohana provinces); vanilla has none.
  - AI mission readiness runs on all cores through `preview_parallel_picks`: missions took 3.9 s, now 2.0 s per 1100
    days, with identical results.
  - Start-army grouping and placement (FUN_1403763a0) is traced in docs/EU4_DECOMPILED_RULES.md, "Start army
    composition and placement". It is not implemented: two province capacity fields and the +0x1548 list remain.
- **Event auto-select, hidden events, self-targeted casus belli.**
  - Auto-select (traced): TriggerEvent FUN_1406f4f40 gives each event with options a deadline of the firing date +
    NGui.AUTO_SELECT_EVENT_MONTHS (4) months (FUN_140756f00, list at gamestate +0x1e98). Past the deadline the event
    window (FUN_1410bbeb0 -> FUN_1410bc580) picks the first option whose trigger holds (FUN_1410ba1a0, window +0x30).
    Multiplayer waits while players are missing. Mercator: `preview_auto_select_events`, daily, for the player's
    pending_events and the seats' seat_events.
  - `hidden = yes` events of human countries run like the AI's, without a popup (Harbor #436: Ante Bellum ab_start.0
    runs for the players in EU4). Partly traced: TriggerEvent sends an event flagged at +0xa61 to the AI option path
    in multiplayer; that +0xa61 is `hidden`, and single-player behaviour, are not confirmed.
  - No casus belli against oneself in either direction (Harbor #429, observed in original EU4 with Anbennar).
  - on_startup order (Harbor #440): eu4.exe fires it leaving the lobby (FUN_140843680) for the gamestate list +0x1d08
    (FUN_14075f110): countries with provinces, three special tags (REB/PIR/NAT, inferred from country_tags order)
    and countries with +0xd28 set (unknown, not done). REB, first, takes a once-only event any country qualifies
    for (Anbennar centaur.3). A due AI copy of a once-only event now counts as spent, as TriggerEvent marks it at
    once; REB/PIR/NAT run their events. Vanilla's day-5 events are unchanged.
  - PREV = { } from a province scope entered from a country now enters that country (it was skipped), and
    infantry/cavalry/artillery = PREV there raises the country's regiment in that province: Anbennar's centaur.3 and
    centaur.200 give I72/I74 four cavalry in original EU4 (Harbor #452/#456, observed, not traced in eu4.exe).
  - Disaster progress and moving lists are sized independently (#447: a restored record may carry only progress).
  - Start armies (FUN_1403771b0, lines 252-269 of the decompile): without an infantry type the infantry share goes to
    cavalry, so a cavalry-only country (Anbennar's centaurs) raises its whole start army as cavalry (#463). Not done:
    an artillery-only country, and the start army's home-province order (the country +0x14b0 +0x338 list).
  - kill_units = { who type amount } (province scope) removes up to amount of who's units whose kind or unit key is
    type in the province (Anbennar's setup event trims I78 and its vassals, #474). Removal order not traced.
  - Liberty desire is computed once before on_startup (EU4's setup runs two monthly updates first; #489), and for
    subject types whose copy_from chain reaches vassal / march / appanage / daimyo_vassal / personal_union (#487; vanilla's
    client, pronoia, incorporated, soyurghal and union variants included, not checked against saves).
  - Performance: the alliance day holds a per-owner province index (preview_owner_index); claim / core_claim walk it.
  - Ruler and heir flags keep their set day (preview_country::ruler_flag_days / heir_flag_days, beside the flag lists,
    catalog.today's scale, negative for history, INT_MIN unknown; Harbor #460/#466). History repeats are kept. Cleared
    with the holder (new ruler, new heir). had_ruler_flag / had_heir_flag read them (an unknown day: undecided).
  - Disaster slots (Harbor #405): the country reset FUN_1402e1a30 sizes and zeroes progress (+0xcb0) and moving
    (+0xcc8) to the disaster count, and the save reader keeps a missing vector empty. Mercator sizes every country's
    slots at the start, and add_disaster_progress changes nothing without a slot. Still differs: the monthly update
    sizes slots for owned countries, and what EU4 does monthly with an empty vector is not traced.
- **Lower-case logical operators** (Codex #409). Triggers read `not`, `or` and `and` in any case
  (`preview_logic_key`, eu4_preview_defines.hpp); vanilla writes `not = {` 212 times and `or = {` 92 times. Before
  this they were undecided. flavor_geo.1 (on_startup) now fires as in original EU4: GEO legitimacy 100 -> 80,
  geo_powerful_nobles, geo_received_starting_event. France's flavor_fra.206 also fires, and its popup is set aside
  by the interface test while it clicks the map.
- **Rebels and peacetime army movement** (the disasters' remaining prerequisite; owner: "the ai should be able to
  move armies around when at peace", and rebels are not to be treated as a war). eu4_preview_rebels.hpp.
  Traced:
  - spawn_rebels (FUN_1406158a0, province scope only): type, size, culture, religion, win, as_if_faction, estate.
  - Size (FUN_140a86f50): REVOLT_SIZE_DEVELOPMENT_MULTIPLIER x development; without as_if_faction + REVOLT_SIZE_BASE
    and x (1 + military tech x REVOLT_TECH_IMPACT); x the overextension factor; x size (x estate influence); capped
    by force limit and supply limit, floored by the siege need and 2 x SIEGE_FORCE_NEEDED_MULTIPLIER; rounded up.
    Two halvings in the function are not identified and not applied.
  - The army (FUN_140a9c530): the type's infantry/cavalry/artillery shares and the country's unit types.
  - `win` hands the province to REB (FUN_140a015c0).
  - common/rebel_types: shares, morale, resilient, movement_evaluation, siege_won_trigger/effect.
  Triggers and effects: num_of_rebel_armies, has_spawned_rebels, has_rebel_faction,
  num_of_rebel_controlled_provinces, clear_rebels.
  Stand-ins (not traced):
  - Hostility: `preview_armies_hostile` makes REB and a country with its rebels (or REB-held land) fight, siege and
    take attrition without a war; preview_at_war is unchanged.
  - Rebel armies fight with the stats of the country they rise in; their maximum morale is its land morale x the
    type's morale (its maintenance slider does not cut it). They move by movement_evaluation, retreat to a neighbour
    with no hostile army and are destroyed with none; non-resilient ones disband on retreat; a faction with no army ends.
  - The AI's peacetime moves (a stand-in for FUN_14014acc0): armies outside their land return home; with rebels it
    gathers against stronger rebel armies, then attacks them and retakes REB-held provinces. Rebels raise the AI's
    land maintenance to at least 0.5 (part of FUN_1400b5700's rebels-or-foreign-armies case).
  - Unrest-driven factions (2026-12-16; docs/EU4_DECOMPILED_RULES.md "Rebel factions"): each month a province keeps its
    faction while unrest >= 0 and progress > 20%, else takes the type with the highest spawn_chance (ROOT the province;
    `owner`, `tolerance_to_this`, `nationalism_debug`, culture/religion = ROOT supported for it); factions per type and
    key (nationalists' tag by the traced CalcNationalismTag scoring, religion for religious rebels). Progress +10% when
    rand%1000 < chance (FUN_140aa6f60), not on the start date, blocked for recently bankrupt AI countries while a human
    plays; at 100% with unrest the faction rises (FUN_140a85650: recent_uprising, armies by development). France
    1445.2.2 save: 2,324 of 2,472 provinces in a faction of the same country and type; 66 of the rest are Ming ties
    that EU4 breaks in a type order not yet traced (rules doc). `<state dump>.revolts` lists them.
  The player hears "revolt" when one of its factions rises. Not done: demands enforced, leaders, relocation, rebels
  breaking a country, support rebels, nothing else; the REVOLT_LOG line goes to the message log (below). Nationalist targets honour common/revolt_triggers (country +0x2190).
  1100 days from 1444: 14 risings, 10 ended; CAS infantes_of_aragon ends on day 476. The run took 122 s (87 s for
  the run before the last fixes); the extra time is in AI alliances, decisions and crown land, not rebels (41 ms).
  MERCATOR_TRACE_REBELS=1 prints spawns, sieges won, ends, AI hunts and a 90-day status per country.
- **Disasters** (owner: "add disasters and all required prerequisites", and the disaster alert).
  eu4_preview_disasters.hpp, monthly `preview_disasters_month`, traced from FUN_1403e0c30 (country.cpp):
  - potential, can_start, can_stop, progress and down_progress, in thousandths as eu4.exe keeps them;
  - with no down_progress, can_stop resets progress to 0 (+0x520);
  - on_progress_effect, and the `<key>_progress` variable;
  - the start (FUN_1403e0ab0): on_start event, on_start_effect, the modifier while running;
  - on_monthly through the on_action runner (both use FUN_140943d00; `preview_run_on_action_block`);
  - the end in the month can_end holds, with on_end. This is approximate: where eu4.exe ends a disaster is not traced.

  Triggers: has_disaster, has_any_disaster, has_any_estate_disaster_active, has_disaster_progress, plus two that
  disaster conditions needed: heir_dynasty and average_home_autonomy (a plain mean on the capital's continent,
  approximate). Effects: end_disaster, add_disaster_progress, add_disaster_modifier (gone at the end).

  Other pieces:
  - alert_incoming_disaster (case 0xe of FUN_140df5860), with ALERT_DISASTER_ENTRY lines.
  - The stability view's disaster slots show EU4's progress frame and bar, with a progress/change tooltip.
  - A history heir whose death_date is before the start is dropped (14 of 16 such countries have no heir in the 1444
    save, Granada among them).

  Checked against France1445_02_02 (MERCATOR_DLCS=<its meta>): ENG war_of_the_roses 7.5 and GRA
  granada_succession_war 12.0 on 1445.2.2, both exact; nothing running, as in the save.
  MERCATOR_TRACE_DISASTERS=1 prints starts, ends, monthly progress and a first-month audit of undecided conditions
  (none in vanilla now); MERCATOR_TRACE_DISASTER_TAG=<tag> prints one country's can_start answers.

  Rebels are simulated now (spawn_rebels and unrest-driven factions, below). Not here: ended_by_country_breaking_to_rebels, stability_hit_on_war, the
  player's start notification, DISASTER_PROGRESS_WHY lines. Cost: disasters_month 2.5 s per 1100 days (94.8 s total).
- **Message log** (2026-12-16): catalog.message_log holds the humans' messages (type, text, day, province; at most
  200). menubar.gui messagelog_window is drawn from its gui values (GFX_log_bg, listbox at (120, 10), logtext rows 18 px
  with spacing 5, vic_18): it slides up from the screen's bottom (1000 ms, decelerated) while the cursor is over it or the
  12 px strip below it, newest first. The hover rule and the order are Mercator's choices (not traced). Written: REVOLT
  (REVOLT_LOG), and from day-to-day state changes (preview_log_state_messages) DECLWAR, WEDECLWAR, ENDOFWARPOPUP,
  STABINCREASE and STABDROP; LANDBATTLEOVER, NAVALBATTLEOVER and SIEGEOVER (won/lost; the names "Battle of",
  "Siege of" + province are Mercator's); WEMILALLHONOUR and MILALLHONOUR (war calls); and the player's diplomatic
  outcomes (MILALLACCEPT/REJECT, MILALLWEBAN, IMPROVERELATIONS, ROYMARACCEPT/REJECT, ROYMARWEBREAK); SIEGEUS and SIEGETHEM
  when a siege starts.
  interface/messagetypes.txt decides which reach the log (any block with log = yes; ENDOFWARPOPUP is popup-only, not
  logged). The wheel over the log scrolls back through older lines. Popups: popup = yes types with a <TYPE>_1 line queue
  EU4's DefaultPopup (eu3dialog.gui; header, Line1-6, CenterOK = _BTN1, Enter closes it), $MONARCHTITLE$ = MY + ruler
  title (FUN_140317b30/FUN_140315ad0), unfilled tokens dropped. A message with a province shows OK (_BTN2) and "Go to" (_BTN3,
  centres the map) in place of CenterOK (FUN_1408c7790; its condition, the message's +0x60, is inferred to be the
  province). Shields: the player left, the message's other country right (Mercator's choice). Land battle popups fill USNUM/USLOSS/THEIRNUM/THEIRLOST/OTHER/OTHERRESULT (men left plus
  losses). Siege popups fill TIME (days since the siege began), REASON (SIEGE_ASSAULT if stormed, else SIEGE_DEFEAT),
  WINNER and RESDESC (KILL after an assault, else LIVE; pairing Mercator's). Naval popups fill SHIPS/THEIRSHIP, CAPTURE (a number), WINNER (adjective), OTHER, OTHERRESULT.
  Header and footer decorations drawn (the footer's y = -280 read as 280).
  The Settings button opens messagesettings.gui (log, popup, on map, pause, icon per type; OK/Enter applies, Cancel/
  Escape drops). Log, popup and pause take effect (a pausing type pops up and stops the clock,
  apply_day_effects); on map floats <TYPE>_MAP ("Revolt!") over the message's
  province for 3 s, rising and fading (timings and font are Mercator's; types without _MAP or without a province, such
  as war declarations, show nothing: inferred, not traced). Icon is kept only. Saved in mercator_settings.txt as
  message.<TYPE>=log,popup,onmap,pause,icon (yes/no), replacing messagetypes.txt's values at start. Not done: the
  other messagetypes.txt types with log = yes. The filter checkboxes work: the five category buttons hide by
  messagetypes.txt msg_icontype (combat, diplo, gov, trade, event; inferred from the sprite names, EU4's mapping is
  not traced), logfilter_me hides the player's own lines; logfilter_interesting/other are drawn, with nothing behind
  them (Mercator logs only the player's messages). The interface GPU test captures <out>-messagelog.bmp.
- **Alert icons** (owner: "add the popups including sliding animations and dismissal", EU4's alert banners under the
  top bar). eu4_preview_alerts.hpp: the 114 alert ids of FUN_140df20f0 (id = GFX_alerticons frame), categories, banners
  and sounds from common/alerts.txt (mod overlay; unlisted alerts stay disabled). world_preview_ui_win.hpp
  `set_alerts`/`animate_alerts`/`draw_alerts`: slot order (after the last shown alert of the same or higher category,
  FUN_140e06fb0), the fall/bounce and sideways easing of FUN_140df5860, the 20-frame HIGH banner, right-click dismiss
  and Shift+right-click disable (FUN_140e02120; disabled is per session, EU4 saves it), tooltips from
  <name>_instant/_delayed + ALERT_RIGHTCLICK in EU4's tooltip box, new_alert on arrival. Refreshed after each day and
  when the campaign country changes (`refresh_alerts`; MERCATOR_TRACE_ALERTS=1 prints the ids). Hidden-window
  captures draw them at rest. Conditions so far: advisor slot, at war, national decisions, disputed succession
  (dynasty rule of case 0xf, partial), max monarch power, too few rivals, merchant idle (case 0x5d, partial), seize
  land / call diet / sell titles. France 1444 vs EU4: same row except merchant idle (Mercator's player has unplaced
  merchants; unverified whether EU4 places a human's start merchants) and disputed succession (EU4 shows it; every
  de Valois realm has an heir in Mercator, so the target set is unknown). Also: eu4_preview_sprites.hpp refused
  sprites over 32 frames, which hid GFX_alerticons (114).
- **Simulation worker thread** (owner: keep rendering and input responsive whatever the speed; snapshots, authoritative
  commands, determinism, benchmarks before and after). `simulate_day()` in world_preview_win.cpp is the one day step:
  headless runs, tests and probes call it on the interface thread through `update_calendar`; the interactive map runs
  it on `sim_thread_main` against `worker_catalog`, the authoritative state. The interface draws `data.catalog`, a
  snapshot copied between days by `preview_catalog_publish` (world_preview_snapshot.hpp). Members a snapshot never
  copies (static assets and the interface's own colours and labels) are listed once in `preview_for_kept_members`:
  a new catalog member that only loaders write belongs there, anything the day step writes must not. Every window
  message that can carry a command runs inside `sim_transaction`: the simulation stops at the next day boundary, the
  authoritative state is swapped in, the command runs on it, and a snapshot is published, so commands apply between
  days in the order given, as before. Day effects for the view (ownership views, event year, invalidate) are queued by
  the day step and applied on the interface thread. At speed 5 a snapshot is published at most every 100 ms. The
  worker stays off with tick hooks registered or `MERCATOR_SIM_THREAD=0`. Commands are interface actions run as
  transactions, not yet serialisable command objects: those are the next step for multiplayer replay.
  Test switches: `MERCATOR_FRAME_PROFILE_UNTIL_DAY` (both threads stop on the same day),
  `MERCATOR_FRAME_PROFILE_COMMAND_DAY` (a loan taken as a transaction on that day), `MERCATOR_FRAME_PROFILE_AFTER_DAYS`.
  Checked: threaded and synchronous state dumps identical at day 400 with and without the command; the seeded
  1100-day run and the s44/s45 exactness dumps identical to before the thread.
  Benchmarks on an idle machine (600 frames, seed 7, hidden window), before -> after:
  speed 3: 3.2 -> 3.4 days/s, 69 -> 71 fps, worst frame 1939 -> 69 ms;
  speed 5: 6.7 -> 8.0 days/s, 6.7 -> 60 fps, worst frame 1971 -> 84 ms;
  speed 5 at day 18250 (about 1494): 5.7 -> 14.3 days/s, 5.7 -> 15 fps. The late game's remaining stalls were the
  whole-map border strips rebuilt on the frame after an owner or controller change (about 600 ms):
  `preview_boundaries::flush_strips` now builds its five strip sets in parallel and, while the worker runs
  (`async_strips`), off the drawing thread from copies of the owners and controllers; the map draws the previous
  strips until the build is uploaded. Headless and test runs build them at once, as before. Not yet re-measured
  late with the background builds (that profiling run was cut off).
- **Simulation speed-ups, same results** (sampling profile of the late game: about 40% of the day in string compares and
  hashing, a third of the day under the trigger evaluator): literal key compares are `string_view` compares (no strlen
  per compare); `preview_eval_trigger_node_impl` keeps the commonest leaves and AND/OR/NOT and calls the long chain,
  `preview_eval_trigger_node_slow`, out of line (frame 128 bytes instead of 31 KB, so nesting no longer probes the
  stack); defines and scripted triggers use `preview_fast_hash`; `start_modifiers` takes `string_view` lookups with a
  hash equal to std::hash<std::string> (same buckets, same iteration order). All threads have a 16 MB stack
  (CMakeLists, /STACK): the 31 KB frame once overflowed 1 MB on a deep script, and mods may nest deeper. Wall times of
  the 1100-day check run vary with machine load (28 s a year in one run, 36-41 s in another, against 31-33 s before):
  the speed-up of the day itself is not yet measured cleanly; profile a late game with MERCATOR_SAMPLE_PROFILE first. Determinism checked as above.
- **Profiling tools**: `MERCATOR_SAMPLE_PROFILE=<file>` samples the simulation thread's stack about every millisecond and
  writes self and inclusive counts with inlined functions resolved from the PDB (world_preview_sampler.hpp; keep the
  .pdb next to the .exe); `MERCATOR_SAMPLE_FROM_DAY` starts it later. `MERCATOR_CRASH_STACK=1` prints a crash's stack.
  `tools/eu4_parity/run_game.ps1` now always runs with a hidden window.
- **Merchants as EU4 sends them** (owner: match EU4, never silently move a merchant): the trade page's Send opens
  `send_merchant_window` (countrytradeview.gui geometry): Collect from Trade (office), Transfer Trade Power toward each
  outgoing link (transit), Cancel, Recall. `preview_merchant_command_refusal` (eu4_preview_trade.hpp) mirrors
  FUN_14101ccf0 over FUN_1403532c0: home node cannot transfer (TRADE_TRANSIT_NODE_CAPITAL), the button of the task
  the merchant already does is refused, a new merchant needs a free one (TRADER_FREE_ENVOY: an unassigned envoy;
  verified that eu4.exe never takes a busy one), the node discovered and in range (now one shared
  `preview_trade_node_reachable`, also used by the AI). The home node may have a merchant collecting (EU4 allows it;
  Mercator used to refuse). Not modelled: LACK_TECHNOLOGY_FOR_MERCHANT, steer-locked nodes
  (MERCHANTS_TRADE_STEER_LOCKED), the window's large/huge variants. The AI still moves merchants by its own rule
  (FUN_1401bd350), which is EU4's AI behaviour, not a player action.
- *Harbor P0 (ChatGPT, event 25): nested conditionals and fire_only_once, fixed.*
  - *Nested conditionals:* `preview_run_effect` reset the branch flag for every child of a taken if, so an `else` after
    a taken nested `if` also ran (the analyzer's "nested AI 400 expected, 600 actual"). The flag is now shared by the
    children. The same fix went into the two tooltip describers (`preview_describe_effect` and the scope block).
    The other effect loops already declared it outside the loop.
  - *fire_only_once, as eu4.exe does it:*
    - the parser FUN_1406ee910 reads token 0x2afd into event +0xa5f;
    - the `country_event` effect FUN_1403ce910 and queued delivery FUN_1402ee280 (0x1402ef15f) skip an event already
      in the fired set (FUN_14074b2d0);
    - TriggerEvent FUN_1406f4f40 returns at entry for one, and adds the event to the set (gamestate +0x1e70, saved as
      fired_events by FUN_14074ff30) at its end, after the immediate block and option.
  - *Mercator now:*
    - `event_entry::once` and `catalog.once_only_events` hold the flag;
    - `preview_queue_event` refuses a spent event (fired, or waiting in the player's window, which in EU4 terms has
      already run);
    - `preview_run_ai_events` drops a fired one at delivery;
    - `preview_apply_event_option` returns at entry for a fired event and records the ID once the event has run;
    - the MTTH paths no longer mark on enqueue.
  - *Not done:* restoring fired_events and pending events from a native save (Codex's library: reservations then come
    from the restored queue).
  - *Sim tests:* repeatable 2/2, once-only 1, restored 0, not spent when undelivered, the player's window, nested AI
    400 / human 200, else_if.
- **Click sounds** (e607e1f): `read_preview_sounds` in `eu4_ui_parse.hpp` reads `sound/*.asset` through the overlay
  (a mod's file replaces the game's file of the same name; 232 sounds on vanilla). A button plays its `clicksound`, else
  its sprite's (`preview_sprite::clicksound`, from interface/*.gfx), else the nearest `mercator_default_clicksound`
  above it (campaign.gui sets "click"); `no_clicksound = yes` silences it. The frontend records each painted button's
  sound by target (`click_sounds`, `click_sound_of`); `play_click` in `world_preview_win.cpp` plays it through Alice's
  DirectShow `sound::audio_instance` at asset volume x master x interface volume. Hidden-window runs are silent.
  Open: eu4.exe's own `default_clicksound` (string 141ff5fac, no direct code reference found) is untraced.
- **State sounds** (preview_state_sound, eu4_preview_events.hpp; played after each day by refresh_state_sounds):
  - stabilityup / stabilitydown from FUN_140337d20;
  - declarewar (the player declares) and declarewar_onus (declared on the player) from FUN_140501290;
  - peace_accepted from FUN_140598ed0, played whenever the player leaves a war (which party EU4 checks is not traced).
  The tab_* names in eu4.exe are the topbar's GUI element names (FUN_140b7caf0, FUN_140816680); no code that plays
  them as sounds was found, so tab sounds stay off.
- **Unit sounds**:
  - Selecting an army plays army_click, and a fleet boat_click. Neither restarts while it still plays (FUN_140d41b60).
  - A right-click move order plays army_move / navy_move when a path is found, else illegal_moveorder (FUN_140d429e0).
    When several units are ordered, the last unit's sound is heard.
  - The merge button plays mergearmynavy (FUN_141470b20) and split-in-half plays split_army_fleet (FUN_14146a200). Both
    play unconditionally in the button handler, before the command. A MERCATOR_FRAME_PROFILE_MERGE run logs both.
  The other split_army_fleet callers (FUN_14144f720 and four more; probably detach siege or damaged) are not read, so
  those buttons keep their GUI click sound.
- **Music** (owner approved the stb_vorbis download, 2026-12-15):
  - Third-party code: dependencies/stb/stb_vorbis.c is v1.25 from github.com/nothings/stb, MIT or public domain,
    sha256 97a8febc...b764.
  - Player: src/extension/eu4_music_win.cpp compiles it with the repo's miniaudio 0.11.21 (WASAPI on Windows) in its
    own file, with warnings off (third-party). preview_music_player (eu4_music.hpp) streams one track at a time.
    DirectShow and Media Foundation have no Ogg decoder on a stock install (MF returned 0xc00d36c4 here).
  - Songs: import reads music/*.asset (name -> file) and music/*.txt (song chances) through the overlay into
    preview_catalog::songs. DLC music packs inside dlc archives are not read.
  - Selection (preview::update_music, each frame): outside a campaign maintheme loops. In play, at a song's end the next
    is drawn by its chance: modifier factors whose triggers hold for the player, base 1 (preview_ai_will_do). The song
    just played is left out while another has weight. eu4.exe's draw is not traced; the repeat rule is a choice.
    Volume is master x music.
  - Checked: all 24 vanilla tracks decode through the same code (44.1 kHz stereo, 99-341 s, non-silent). A hidden run
    logs "music theageofdiscovery" for France at peace (MERCATOR_SOUND_LOG; silent runs pick songs without a device).
    Not yet heard in a visible window.
- `MERCATOR_SOUND_LOG=<file>` logs every sound asked for, also in silent hidden-window runs. The army study
  (`MERCATOR_ARMY_STUDY=236 MERCATOR_ARMY_PANEL=1 MERCATOR_DECLARE_STUDY=1 MERCATOR_DIPLO_STUDY=1`) logs new_alert,
  army_click x2, declarewar and peace_accepted. On failure the study's report holds only the error.
- The army study's march (MERCATOR_ARMY_PANEL=1) wanted an English army reachable by land from Paris. England's 1444
  land armies stand in England (236 and 238; the England1444 save's are at 236 and 4374), so it failed. It now falls
  back to the nearest reachable land army whose owner holds two or more forts (Burgundy from 183), and runs to the end.
- **Recruit General** (military view `military_button_recruit_general`, `preview_recruit_general` in
  eu4_preview_events.hpp). From eu4.exe:
  - Cost: PS_BUY_GENERAL x (1 + leader_cost + general_cost), finished with all_power_cost (FUN_140951980 type 3).
  - Pips: FUN_140863420 / FUN_140863210, rolled from army tradition x REGULAR_LEADER_POWER within
    LEADER_MIN_PIPS .. LEADER_MAX_PIPS + max_general_*; the leader_land_* modifiers are added.
  - The general joins the country's leader list unassigned and is named from leader_names.
  - Live FRA (hook `MERCATOR_FRAME_PROFILE_RECRUIT_GENERAL`): 96 -> 46 military power, 3 pips at 13 tradition
    (exe range 2-8); the next clicks were refused.
  - Not done: leader death and ageing, and the AI recruiting generals.
- **Assigning leaders** (army card leader button -> EU4's leader picker, unitpanel_sub.gui `leader_selection_panel`;
  `preview_assign_leader` / `preview_remove_leader` in eu4_preview_military_sim.hpp). `preview_army::leader` indexes
  `catalog.management[owner].leaders`.
  - From eu4.exe: moving a leader is refused in combat, embarked or in hostile territory (FUN_140862a70). A land army
    takes any general (FUN_140862fa0). The row tooltip is built as FUN_14145ddb0.
  - Not ported: condottieri, mercenary-company and fleet-at-sea cases, the reassign confirmation dialog, and the sort
    buttons (drawn, inert).
  - Live FRA (hook `MERCATOR_FRAME_PROFILE_LEADER`, BMP via `MERCATOR_FRAME_PROFILE_LEADER_CAPTURE`): Armée royale
    Dunois -> a recruited general through the picker. The 1100-day run matches mng-* exactly.
- **Leader registry for native saves** (Harbor #107): `preview_historical_management::roster`, parallel to
  `leaders` / `leader_frames`, never shrinks.
  - Fields: a catalog-unique id (`next_leader_id`), type, raw name, unshifted fire/shock/maneuver/siege pips, and
    recruited / death as 365-day calendar days (death INT_MAX = none).
  - An army's `leader` is the roster index (-1 = no leader); a roster entry no army points to is unassigned.
  - `management` is transferred, so the capture and replacement carry it.
- **Dismiss and detach leaders** (military view leader rows; `preview_dismiss_leader` / `preview_detach_leader`).
  - From FUN_140fac140: dismissing is refused while the leader commands (CV_MILITARY_DISMISS_LEADER_NOTCOMM);
    detaching needs a unit (_NOATTACHED). The tooltip is CV_MILITARY_DETACH with $ARMY$ and $LOCATION$.
  - Dismissal sets the roster death to today. The list shows living leaders and any still in command
    (`preview_leader_listed`); dead or dismissed leaders cannot be assigned.
  - Detach applies the reassignment checks (its confirm command is not traced). The confirmation dialogs are skipped.
  - Live FRA (`MERCATOR_FRAME_PROFILE_LEADER`): Bureau was detached then dismissed, Dunois dismissed.
- **Leader upkeep** (`preview_leader_upkeep`, eu4_preview_military_sim.hpp; both monthly power loops).
  - From FUN_140384a60: land leaders beyond the land pool cost NMilitary.LEADER_MAINTENANCE_COST military power each
    per month, and naval leaders beyond the naval pool cost diplomatic power.
  - Pools (FUN_1403841b0 / FUN_140384450): whole free_leader_pool plus whole free_land/navy_leader_pool.
    free_leader_pool comes from base_values, the power_projection static and ai_nation for AI countries.
  - The land_forcelimit / naval_forcelimit statics add 1.25 per 100 force limit. That scale comes from the game
    file's comment; the exe's scaling isn't traced.
  - At day 30 no country pays (probe `MERCATOR_FRAME_PROFILE_LEADER_UPKEEP`; FRA land 2/2). A third recruited
    general costs France 1 military power a month.
  - The military view's ARMY/NAVY_LEADER_LABEL uses the same counts and pools.
- **Promote / demote culture** (`preview_promote_culture` / `preview_demote_culture`, government view rows, actions
  culture_promote / culture_demote with the row; frontend.culture_row_key maps rows to keys): checks FUN_1402fae60 /
  FUN_1402fb700, costs FUN_1409526d0 types 0x21 / 0x22 (PS_ADD / PS_REMOVE_ACCEPTED_CULTURE x (1 + promote_culture_cost)),
  demote gives the culture's provinces accepted_culture_demoted for PS_REMOVE_ACCEPTED_CULTURE_UNREST_DURATION x 360 days.
  Also new: the add_accepted_culture / remove_accepted_culture effects (were unhandled). Live (hook CULTURE): TUR
  demotes Bulgarian (96 -> 86 dip, unrest +7 = 5 + the non-accepted term), CAS Galician refused TOO_MANY. AI runs
  identical to spd-*. Approximation: empires' auto-accepted group cultures count against the slots.
- **Several human seats** (catalog.humans + preview_human(catalog, id, player) in world_preview_catalog.hpp; Harbor
  #265): every AI pass (53 sites in the sim headers, the daily loops in world_preview_win.cpp) skips a country that is the
  player or marked in catalog.humans, and the `ai` / human-weight checks treat it as human. MERCATOR_HUMAN_TAGS=TAG,TAG sets
  it at the campaign start (lab use). Byte-identical to b6 without seats; with VIJ,SOL their AI purchases stop. Still
  single-seat: was_player and the UI's own country. Commands for another seat: call the preview_* actions with that
  country (activate_ui only acts for the local seat). Seat events wait in catalog.seat_events (preview_queue_event) and
  run through preview_answer_seat_event(catalog, country, index, option, year), with the AI-event delivery checks;
  merchants are per country already (preview_merchant_command), and has_merchant is decided for every seat. Quiet
  headless 1100 days: 82 s of day work, 7.1 / 27.6 / 25.3 s a year.
- **Stale states dropped** (preview_drop_stale_states in world_preview_catalog.hpp; Harbor #266): after a peace
  cession, an annexation or a colonial-nation release, the losing country's states in areas where it owns nothing are
  removed (inferred from saves' map_area_data). Identical to b6 over 1100 days.
- **Raising the government rank** (government view's government_upgrade; preview_upgrade_rank in eu4_preview_events.hpp):
  FUN_1403167b0 precondition, FUN_140317620 allowed rank (MAX_GOV_RANK; a reform's fixed_rank; the emperor held at the
  maximum; subject types' max_government_rank; Empire members HRE_MAX_RANK, electors HRE_MAX_RANK_ELECTOR), development
  and prestige requirements, executor FUN_1402bac00. The executor adds the MIN_PRESTIGE_FOR_GOV_RANK_* value itself
  (+50 kingdom, +75 empire; 0x14233e4fc confirmed by the loader and the raw `mov`), not PRESTIGE_GAIN_*: worth a live
  check. Rank modifiers (common/government_ranks) are swapped. The AI raises its rank whenever allowed (FUN_1400b0fa0,
  daily, before making states); none did in 1100 days (b9 unchanged). total_development is now recounted in
  preview_aggregate_economy (it was the start date's).
- **Strengthen government** (government view; preview_strengthen_government in eu4_preview_events.hpp): FUN_1403f78e0
  precondition, FUN_1403f8520 executor, cost case 0x23 (PS_STRENGTHEN_GOVERNMENT, military power). The value raised by
  eu4.exe's order: horde unity, meritocracy, legitimacy (monarchy), republican tradition (republic or dictatorship),
  devotion; STRENGTHEN_GOVERNMENT_* defines; STR_GOV_* tooltips. Revolutionary zeal not modelled.
- **Scripted wars between AI countries** (declare_war_with_cb in eu4_preview_events.hpp): no longer limited to wars
  involving the player, now that the AI makes peace. MERCATOR_SCRIPT_WAR_DEBUG=1 logs each on stderr. In 1100 days:
  TIM -> QOM (cb_tim_crush_rebellion) and SRH -> DLH (cb_core); baseline b9 (1447: 33 wars, 25 started; EU4 starts about
  9 a year, so the excess is the declaration funnel's, not these). was_player is true for every human seat.
- **The AI strengthens its government and promotes mercantilism** (preview_ai_spend_power, FUN_1400ba2b0): military
  block, in place of the last development step, when FUN_1400bea40 holds (horde unity / a monarchy's legitimacy below
  80, republican tradition below 90, devotion below 80; never meritocracy alone) and the cost is within the power;
  diplomatic block after develop 1000, when diplomatic tech is more than one level ahead of both others. No pool test
  for either. The military block's gates before the step (decompile at 0x1400bb6xx): tech allowed and at most 5 years
  ahead buys tech; develop 1000 only at half power; tech allowed with d <= 250 at half power buys tech. Still too
  active: 22 strengthenings in 1100 days (ING, MAM, PLB, LRI at legitimacy 0-30, mil tech 8 years ahead, under half
  power) where Harbor #308's EU4 1.37 run (38 snapshots, 1444-1447) shows none, KND at 19.6 legitimacy and 164 military
  power among them. A gate IS missing (Harbor #326, which corrects bf63c21's note here): in EU4, 9 landed AI monarchies
  over 179 country-months had legitimacy < 80, military power >= 100 and mil tech 3 with tech 4 (1453) 6-8 years
  ahead, the same state as Mercator's strengtheners, and none strengthened or spent military power at all (ASK
  legitimacy 6, MAJ 50, KND 20). The prime suspect is the block's entry test, power - pool <= country +0x3f0 + 10
  (+0x3e8 / +0x3ec for the other two), with +0x3f0 taken as 0: a reserve larger than the power would skip the block
  entirely. But no instruction in eu4.exe stores to a country's +0x3e8..0x3f0 by displacement (DispStores.java, all
  199 writers checked), so it is probably always 0. Also ruled out statically for these countries: FUN_1400a5480 (holy
  orders: Christian only), the at-war bVar33 branch, the idea steps (no groups at the start), the predicate
  FUN_1400bea40 (legitimacy +0x1090 via FUN_140362b70) and the command's validity (vtable 141c554c0 +0x40 ->
  FUN_14094f250 case 0x23 -> FUN_1403f78e0, whose only extra test is Rights of Man, DAT_14233ff20, now ported). Open;
  not chased further (playable campaign first). Mercator's lower
  legitimacy otherwise comes from successions during play (MAM: Jaqmaq dies ~day 180, Yalbay starts at 30); EU4's MAM
  sits at 90 from flavor_mam.111.b. MERCATOR_TRACE_TAG=TAG prints a country's legitimacy, its yearly modifier,
  prestige, stability, military power and ruler each month.
- **Advisors from events take scoped cultures and religions** (define_advisor in eu4_preview_events.hpp):
  `religion` / `culture` = event_target:<name>, FROM, PREV or THIS resolve to that province's or country's own value
  (Harbor #332: rising_star_advisor stored the literal event_target:wrong_religion_province). Unresolvable scopes keep
  the country's.
- **National ideas show as unlocked** in the ideas view (nation_idea_N_taken / _state, nation_ideas_progress_tip from
  national_ideas_unlocked; one per 3 ideas taken, preview_buy_idea), replacing "idea progress is not simulated".
- **Nation formation and the decision audit** (eu4_preview_events.hpp preview_change_tag, preview_audit_decisions).
  `change_tag = TAG` gives the country the dormant tag's identity in its own slot (provinces, armies, player seat stay):
  tag, name, adjective, flag, colour, national ideas (traditions/unlocked ideas/ambition swapped on its modifiers, as
  many ideas unlocked), monarch/army/fleet/leader names, historical idea groups, the tag's province name set; the
  dormant slot keeps the old identity (formed_from). Also: swap_non_generic_missions, override/restore_country_name,
  restore_country_color, set_government_rank, set_capital (PREV from move_capital_effect; province-scope scripted
  effects, prev_scope_province), change_primary_culture, change_technology_group,
  change_unit_type, country-scope add_permanent_claim = <id>, complete_mission, every/random_subject_country,
  change_province_name (catalog.province_name_overrides), rename_capital, and [[param] blocks in parameterised
  scripted effects. The map repaints countries whose colour changed (apply_color_changes); the flag cache reloads on
  a path change. MERCATOR_DECISION_AUDIT=<file> on a hidden UI run checks every decision on a copy of the start
  (one shared copy, so earlier decisions affect later ones): 106 of the 123 decisions potential in 1444 run clean.
  Left: add_imperial_influence, elector, mil_power_cost, superregion scopes, apply_sprite_pack,
  add_accepted_culture_or_dip_power; ~390 decisions not potential at the start are not exercised. Saves must carry
  slot->tag changes and the name overrides.
- **Trade map mode branch panels and clicks** (world_preview_ui_win.hpp draw_trade_branch_panels, map_icon_hits;
  world_preview_win.cpp trade block, preview_ui_action::steer_trade). One mapicons.gui trade_route_branch per link
  whose source node the player has discovered (FUN_1410a6ec0 -> FUN_1413378c0): the link's value (node value minus
  retained, times the link's share; EU4's 5% steering bonus is left out), steer_button frame 1 where the player steers
  down it (FUN_1413fcd80), director flags. The anchor is the link's first control point, which matches mm_3_trade
  within about 15 px; EU4's route +0xc8 point was not traced. Steer sends the player's merchant
  (preview_merchant_command); a node panel's click opens its send_merchant_window (EU4 opens the trade node view).
  Node and branch panels shrink with depth like the goods icons, but don't fade. trade_port_icon marks the player's
  home node (FUN_1413db0e0). map_icon_hits are cleared each frame and on select_map_mode.
- **Cardinal map icons** (religion map mode): GFX_cardinal_icon on catalog.cardinals (FUN_14132db70 ->
  FUN_141337c90 type 0x1a, cardinal_mapicon), placed like the goods icons.
- **Slot identity** (Harbor #373/#374/#364): preview_country start_tag and mission_start_tag (the latter swaps with
  swap_non_generic_missions); preview_campaign_validate matches slots by start_tag. Province start_capital_name keeps
  the history name when rename_capital changes capital_name. Colonists arrive daily (preview_colonists_day).
- **Removed** the Mercator-only Map modes / Fit world / Terrain map buttons (campaign.gui realm_map_tools).
- **Religion map mode stripes** (world_preview_win.cpp refresh_religion_palette, religion_stripe). EU4's
  MAPMODE_RELIGION is mode 2 (FUN_140822580); FUN_1412f0b40 case 2 colours by province religion, FUN_1406ec450 gives
  it stripe pass 4 of FUN_1412fdcb0: an owned province whose religion is neither the owner's state nor secondary
  religion (FUN_14036e300) stripes in the owner's state religion colour, alpha 255. Harmonized religions (Confucian
  harmony) are not modelled and still stripe. The palette follows conversions while the mode is shown. Matches
  D:/eu4_ui_runs/mm_5_religion.png (Prague, Brno, Szerem, Bosnia).
- **Ruler and heir religion and culture** (preview_country ruler_religion_key, heir_religion_key, heir_culture_key,
  with ruler_culture_key; empty = the state religion / primary culture; preview_ruler_religion etc.). Read from history
  monarch/heir `religion`/`culture`, define_ruler/define_heir culture and religion (keys or scopes), and
  set_ruler/heir_religion and set_ruler/heir_culture (keys or scopes, `overlord` included). The ruler_religion,
  heir_religion, ruler_culture and new heir_culture triggers read them; the coronation passes the heir's to the ruler;
  new rulers and heirs start with the country's; personal unions copy them; change_religion converts ruler and heir
  (HussiteFaith.txt runs set_ruler_religion = overlord after change_religion for junior partners). The ruler's
  religion does not yet feed anything else (e.g. opinion or legitimacy terms).
- **New colonial nation popup** (campaign.gui new_colonial_country_popup after EU4's NewColonialCountryPopup in
  new_colonial_country_message.gui): when a colonial nation forms for a human overlord (catalog.new_colonial_popups),
  the popup shows NEWCOLONIALCOUNTRY_1/3/4/5, the colonial subject types (is_colony_subtype) as checkboxes
  (preview_change_colonial_type swaps the subject's and overlord's modifier_overlord modifiers), and the name in an
  edit box filled with the suggested name: the region's first `names` entry whose trigger holds for the overlord
  (preview_colonial_nation_name, e.g. "French Canada"). Typing edits it (WM_CHAR), Backspace deletes, Enter, Escape or
  OK confirm. Captured as interface-*-colonial-nation-popup.bmp. Not drawn: the shields (no generated colonial flag),
  the header's $MESSENGER$, the Settings button; the queue is not kept in campaign captures.
- **Local seat selector** (world_preview_win.cpp, Harbor #336): MERCATOR_LOCAL_SEAT=TAG makes this client a secondary
  human seat. The country picked at campaign start stays the simulation's authoritative player (primary_seat,
  authoritative_player(): sim_player, captures and restores), the seat is marked in catalog.humans, and the interface
  views and commands the seat. Its event window shows the seat's due catalog.seat_events and answers through
  preview_answer_seat_event. Without the variable nothing changes. Routing a secondary seat's other commands to the
  host is Codex's binding.
- **Colonial nations, player included** (preview_colonial_nations_month, already traced from FUN_1403c8260): a country
  whose capital is outside colonial regions forms one with more than MAX_CROWN_COLONIES (4) cored overseas cities in
  a region; later cities there join it. A sim test now covers 4 -> none, 5 -> nation of all five, 6th joins.
- **Colonies grow a twelfth of their yearly growth each month** (eu4_preview_colonies.hpp; FUN_1409f8720 ends
  total x 1000 / 12000). Harbor #345 measured EU4 +3.333 a month at 40 a year where Mercator added the whole year.
  The yearly total's local growth and colonial-claim bonus/violation terms are still not added.
- **Start rulers and capitals** (eu4_preview_import.hpp): a live country with no history monarch gets one on the start
  date (tag-seeded name, dynasty, skills and age, as preview_new_monarch), and a history capital the country does not
  own is replaced by its first owned land province (Harbor #340: WAI 1106 -> 2738; EU4's pick among several provinces
  is not traced).
- **The player colonises** (EU4's colonisation panel, opened in place of the province view for an uncolonised land
  province: campaign.gui colonisation_window after colonisationpanel.gui, with base values, culture and settlers bar,
  religion, trade good, travel time and Send, the colonist under way, natives; preview_send_colonist
  and preview_send_colonist_refusal in eu4_preview_colonies.hpp): an unowned, known land province with no colony under
  way, a free colonist, and within the colonial range of the country's ports (preview_colony_ports /
  preview_colonial_range, now shared with the AI's choice). The colony grows and is founded by the same monthly update
  as the AI's. Captured as interface-*-province-{uncolonised,natives,colony}.bmp. Not modelled: recalling or
  abandoning a colonist, settler chance, natives' icon rows (numbers stand in), the strait and modifier boxes, the coastal-or-adjacent rule
  (NOCOLONISENONCITYADJACENT), natives and colonial-nation range.
- **The player completes missions** (mission view; preview_mission_ready / preview_complete_mission /
  preview_mission_tooltip in eu4_preview_events.hpp): EU4's mission_entry_button (GFX_mission_icons_frame_complete)
  shows over a mission whose required missions are completed and whose trigger holds (FUN_1408d4fc0, as the AI's pass);
  clicking runs its effect. The rewards glow shows with it (inferred). Missions are greyed until their prerequisites are
  completed (was: only at the start date). The tooltip lists the state, prerequisites, each top-level condition with
  whether it holds, and the effects. The AI's pass (preview_ai_missions) calls the same completion. Gui arguments
  "row+N" add N to a list row's id; a mission row's id is its row x 8. Branch choices made in play are not modelled.
- **Blockaded ports lose trade power**: the static modifier blockaded's province_trade_power_modifier (-1) adds to the
  sum as occupied and under_siege do (inferred from those two; not observed live). 1100-day run unchanged (b11).
- **Promote mercantilism** (trade view; preview_promote_mercantilism in eu4_preview_events.hpp): FUN_1403f47a0's
  checks (ALREADY_MAX_MERC at 100, NO_PROMOTE_MERC_NO_POINTS), cost PS_PROMOTE_MERCANTILISM x (1 + mercantilism_cost) with
  all_power_cost in diplomatic power, +PROMOTE_MERCANTILISM_INCREASE. Tooltip PROMOTE_MERCANTILISM + PROMOTE_MERC_IRO.
  Gap: EU4's confirmation dialog (CV_PROMOTE_MERCANTILISM_DESC); the AI does not promote.
- **Occupied and besieged provinces' trade power** (eu4_preview_trade.hpp; Harbor #275/#277/#278 live observations, code
  not traced): an occupied province counts for its controller (preview_trade_power_holder) with the controller's
  modifiers; the static modifiers occupied (-0.5) and under_siege (-0.25) ADD to the province_trade_power_modifier sum;
  the capital (autonomy 0) is the owner's. KAZ in PRM's capital: 6.6 x (1 + 0.18 - 0.5) = 4.488 exactly; Novgorod
  besieged loses 0.25 x 14. Blockades not modelled. Baseline b7 (1447: 25 wars, was 30).
- **The AI makes states** (preview_ai_make_states in eu4_preview_ai_spending.hpp; FUN_1400a63c0 / FUN_1400a0e40,
  every day): while used governing capacity is below capacity, the best-developed territory area that can be a state
  (all owned provinces cored), whose state cost keeps it within capacity, and that is either wholly owned or above
  adjusted development / 250, becomes a state. 1100 days: 2 states (JNP, DAN), 0.6 s in all. Not ported: the trade
  company preference (FUN_14009b7e0) and the province flag +0x958 bit 4. Baseline b5 (D:/mercator_runs/det/b5-*);
  MERCATOR_AI_SPEND_DEBUG prints "ai state TAG area".
- **Territory autonomy floor** (preview_effective_autonomy in world_preview_catalog.hpp; Harbor #236): a province in an
  area that is not its owner's state has at least territory_core / territory_non_core's min_local_autonomy (90) for
  tax, production, gold, force limits, trade power, institutions and the AI's building value. Saves keep the raw value
  (KAZ's white_sea provinces: raw 9.6, and EU4's trade power 1.168 vs 2.023 is exactly x0.55 / x0.952). Gaps: colonial_core's 50, manpower at the start-time scaling. Baseline b4 (D:/mercator_runs/det/b4-*).
- **Mothball all / activate all forts** (military view; preview_set_all_forts_mothballed, preview_fort_counts): the
  player's forts all mothballed (half upkeep, FUN_140157890) or maintained; the label shows active/total, tooltips
  MOTHBALL_ALL / ACTIVATE_ALL with NO_FORTS / ALL_MOTHBALLED / ALL_ACTIVATED while disabled (FUN_140fb4d30). Gaps: EU4's
  confirmation dialog, mothballed garrisons (sieges start at full garrison), per-province mothballing.
- **Conquest autonomy** (preview_enforce_peace; the province SetOwner FUN_140a020f0 with a peace cession's conquest
  flags, peacetreatyimplementation.cpp:824/856): ceded provinces' local autonomy rises to NEconomy.AUTONOMY_AT_CONQUEST
  (50), _CLAIM (40) with the winner's claim, _CORE (0) with its core; never lowered. Not the cause of Harbor #236 (see
  territory autonomy). Changes the AI run; baseline b3 (D:/mercator_runs/det/ca-*).
- **Siege view close and reopen** (actions siege_view_close, siege_view_toggle; frontend.siege_closed_army): the siege
  window's close button hides only the view (it deselected the army), and the army panel's goto_siege_button
  (OPEN_SIEGE_VIEW_UNIT) shows it again; enabled while the army besieges. The button's click object (unit panel +0x4f8)
  is not traced, so this behaviour is inferred from its tooltip.
- **Arrivals join a battle already fought** (preview_advance_military_day; Harbor #238): an army entering a province with
  an ongoing battle joins the side opposite its enemies (with its followers), instead of starting a second battle that
  took the fighting armies' battle index. Changes the AI run (double battles happened there); the new determinism
  baseline is D:/mercator_runs/det/b2-* (spd-* before this).
- **Headless campaigns** (`MERCATOR_HEADLESS=1` with `--eu4-map-ui`, world_preview_win.cpp; Harbor #229-#231): the
  campaign with no window or OpenGL context. The start (campaign_start_setup), MERCATOR_START_TAG (start_tag_campaign),
  MERCATOR_CLOCK_PROFILE's days (run_clock_days) and the units dump are shared lambdas, called by both the windowed and
  the headless start; apply_ownership_views drops map updates without an hwnd; glFlush only with a window. ctest
  mercator_sim_headless runs 30 days. 1100 days headless: state and units identical to the windowed spd-* baseline
  (7.5 / 29.0 / 28.1 s). Codex's dedicated host builds on this (its RestartTrial.inl stays in its staging).
- **Peace ends its sieges at once** (preview_enforce_peace; Harbor #232): sieges whose besieger and holder are no longer
  at war are dropped with the war, not on the next day's siege pass. AI runs identical.
- **Debase currency and declare bankruptcy, the player's buttons** (economy view actions debase_currency, go_bankrupt;
  tooltips after FUN_140ec1aa0). Debase (`preview_debase_currency`, FUN_1405d4900): stored charges (DEBASE_MAX_STORED_MONTHS
  - debase_months) / DEBASE_MONTHS_PER_CHARGE (country +0x109c, now preview_country::debase_months; -1 a month, the
  recharge rate inferred from DEBASE_CURRENCY_EXPLAIN); allowed with a charge and corruption <= DEBASE_MAX_CORRUPTION
  (FUN_14033e360); one charge, or with Shift the most (FUN_1403f6e60: ceil((max - corruption) / added) + 1, at most the
  stored); n x the whole loan size in ducats and n x DEBASE_ADDED_CORRUPTION. The AI's debase also fills debase_months
  (its own test still reads last_debase). Bankruptcy (`preview_bankruptcy_check`, FUN_14033b600): needs a loan and no
  bankruptcy in the last BANKRUPTCY_DURATION years. Live (hook DEBASE): FRA +128 ducats, +2 corruption, 4 charges left;
  bankruptcy cleared the loan, set the static. AI runs identical.
- **War taxes** (`preview_set_war_taxes`, preview_country::war_taxes = country +0xd08; economy view action war_taxes,
  GFX_raise_war_tax frame 2 while raised, tooltip after FUN_140ec1aa0): while raised and at war the war_taxes static
  applies and the month costs NCountry.PS_RAISE_WAR_TAXES x (1 + war_taxes_cost_modifier) military power, clamped to
  [PS_WAR_TAXES_LIMIT_MIN, POWER_MAX] (FUN_14033ce70 / FUN_1409526d0 case 0x18, FUN_140384a60); stopped below 1 military
  power (FUN_1402f36c0, FUN_14033cdd0). has_wartaxes reads the flag. Not ported: the AI raising them, the
  RAISEWARTAXESSTOPPED message. Ruler / heir generals no longer count toward leader upkeep. Live (hook WAR_TAXES): FRA
  at war: land maintenance -0.15, 2 military power a month.
- **Ruler / heir as general** (`preview_convert_monarch_to_general`, `preview_monarch_general_refusal`,
  leader_record::person; military view monarch_general 1 / 2, tooltip after FUN_140b7caf0): free; pips roll as a
  recruited general's with tradition = military skill x 7 + army tradition / 2 (FUN_140a51370). Ruler refusals
  (FUN_140307600): regency, already a general (also history / define_ruler_to_general), female without
  may_recruit_female_generals; heir (FUN_140307910): none, elective, already, female, under 15. The general leaves with
  the person (kill_ruler, kill_heir / remove_heir); the heir's becomes the ruler's at the crowning; a ruler-general
  killed as a leader kills the ruler (succession), an heir-general the heir. is_heir_leader now reads the roster. Not
  ported: union junior, government and game-rule refusals. Live (hook MONARCH_GENERAL): FRA Charles VII 2/1/2/0,
  Louis 0/2/0/1; CAS Juan II, Enrique. Also: the military view's leader pip icons show EU4's hints. AI runs identical.
- **War losses per party** (preview_catalog::war::participants, `preview_war_record_loss`; contract in
  docs/CAMPAIGN_PERSISTENCE.md "Wars: parties and losses"): Codex's 21-value losses.members layout (Harbor #206),
  credited to the unit's owner from land battles, naval battles (sunk, captured), assaults and attrition. Attrition goes
  to the owner's oldest war (not traced). `<MERCATOR_STATE_DUMP>.wars` lists them. AI runs identical to spd-*.
- **Detach damaged** (`preview_detach_damaged`; unit card army_detach_damaged): check FUN_140345420, command
  0x141d1d8d0 (validity FUN_140d635d0, execute FUN_140d63300). Every regiment or ship below full strength moves to a
  new unit, which becomes the selection; refused in combat (CANT_DETACH_IN_COMBAT). Not ported: the troops-aboard
  refusal (no embarked armies), and the DLC repair-and-return mission for fleets (DAT_14233ff3c, FUN_140d6f220,
  UNIT_AUTO_REPAIR_DAMAGED). Live (hook DETACH_DAMAGED, FRA): 13 -> 11 + 2.
- **Reorganize window** (`preview_reorg_transfer`, `preview_regiments_of_kind`; actions reorg_open / reorg_move /
  reorg_kind / reorg_select / reorg_close; campaign.gui "reorg_window" after reorg_window_main.gui and
  reorg_window_sub.gui): the unit panel's button opens the army with a new unit made on the first transfer; the
  selection bar's opens the first two selected units (merge check, REORGANIZE_WRONG_NUMBER_OF_UNITS otherwise).
  Per-regiment arrows and per-kind transfer-all buttons; an emptied unit frees its leader and followers. Capture:
  MERCATOR_ARMY_STUDY=183 MERCATOR_ARMY_PANEL=1 writes -reorg.bmp. Not ported: the Type/Condition sort headers, the
  drill bar and flagship marker in entries, unit-specific band sprites (one band for all).
- **Merge selected units** (`preview_merge_refusal`, `preview_merge_armies`; selection bar army_merge): validity
  FUN_140d60d10 / execute FUN_140d60020. Same owner and province, none fighting or retreating, armies and fleets apart;
  the lowest slot keeps everything; the leader with the higher weighted pips stays (1,1,2,2 land, 0,2,1,1 naval:
  DAT_141c34380 / DAT_141cbc218). Live (hook MERGE, FRA): 13 -> 6 + 7 -> 13. Not modelled: mercenary companies,
  mothballed fleets, embarked armies. AI runs identical to spd-*.
- **Attach / allow attach** (`preview_can_attach`, `preview_toggle_attach`, preview_army::attached_to / allow_attach;
  unit panel buttons army_attach / army_allow_attach): check FUN_141487390 over the province's units with
  FUN_140d565b0 (same kind, friendly owner, own or allow-attach target, target not attached or fighting, neither
  moving). Movement: followers skip their own march and mirror the leader's location / path / progress; the leader
  moves at the slowest of itself and its followers; followers join the leader's battles; preview_order_move on a
  follower, a missing leader or a retreat detaches. Not ported: Shift (attach to a moving unit), the target picker
  (first qualifying unit taken). The AI never attaches. Live (hook ATTACH, FRA): split Armée royale, the half attaches
  and arrives with the leader after 4 steps (day 25). AI runs identical to spd-*.
- **Primary culture** (`preview_set_primary_culture`, the accepted rows' Select button, action culture_select): check
  FUN_1402fa1f0 (accepted or same group; >= 500 thousandths of state development; PS_SET_PRIMARY_CULTURE diplomatic
  power), effect case 0x20 (new primary leaves the accepted list, the old primary is accepted). Not ported:
  CHANGE_CULTURE_CANNOT_GOV_REFORMS. Live (TUR): Turkish 54%, Bulgarian 22.5% / Greek 20.3% refused TOO_WEAK.
- **Recruit admiral / conquistador / explorer** (`preview_recruit_leader`, military view buttons, action recruit_leader
  1-3): CCreateLeaderCommand FUN_14086c1a0. Cost types 4-6 (PS_BUY_ADMIRAL x (1 + leader_cost + admiral_cost);
  conquistador and explorer x (1 + leader_cost)); admiral and explorer paid in diplomatic power. Pips FUN_140863420:
  naval kinds use navy tradition, max_admiral_* and leader_naval_*; conquistador and explorer scale by
  EXPLORER_LEADER_POWER. Requirements: admiral naval force limit >= 1; the others may_explore and not
  can_not_build_colonies. Live (hook RECRUIT_LEADER, ENG): Admiral Davis for 50 dip; the others refused. Explorers and
  conquistadors can be recruited but exploring (terra incognita) is still not modelled.
- **Scorched earth** (`preview_scorch_refusals` / `preview_scorch_earth`, troop panel button): check FUN_140344a40
  (colony, devastation >= 90, already scorched, not controller/owner/enemy, not at war, retreating, PS_SCORCH_EARTH
  power; all refusals listed); effect FUN_140d58840: devastation + SCORCHED_DEVASTATION_IMPACT, scorched_earth for
  SCORCHED_DURATION x 30 days. New `preview_province_timed_modifier` feeds a province's timed modifiers into the
  monthly devastation (local_monthly_devastation) and army speed (local_hostile/friendly_movement_speed). Live (hook
  SCORCH, TUR with a probe war vs BYZ): Edirne 0 -> 10 devastation, monthly -0.92 -> -0.67, mil 176 -> 171. AI runs
  identical to spd-* (the AI never scorches). Not ported: exile, the FUN_140acccf0 check. Nobody is at war on day 0
  (the 1444 save has no active_war), so it can only be used after a war starts.
- **Religion view SEND** (action religion_send, row argument -> frontend.owned_row_province): each province row of
  another religion sends a missionary (preview_send_missionary), with its strength or progress in the tooltip.
  Live (hook RELIGION_SEND, TUR): Edirne, 37 -> 38 missionaries.
- **Consolidate regiments** (`preview_consolidate`, troop panel button): check FUN_1401a5610 (not in combat; a 0-man
  regiment or two under-strength regiments of a kind; else CANNOT_CONSOLIDATE_FULL_STRENGTH); merge FUN_140d691f0 in
  army order within a unit type, morale averaged by men (FUN_140adde10), empty donors removed. Not ported: the
  unidentified +0x64 key and Shift-click. The AI never uses it, so AI runs are unchanged.
- **Army speed** (`preview_army_speed_factor`, FUN_1401a6800 "vSpeed"): daily progress x (1 + movement_speed + maneuver
  x 0.05 + FORCE_MARCH_FACTOR + HOSTILE_TERRITORY_SPEED_MODIFIER when hostile) x (ARTILLERY/INFANTRY/CAVALRY_SPEED of the
  slowest kind / INFANTRY_SPEED). Not ported: shattered retreat, province local_*_movement_speed, attached armies.
  The .253 days-per-texel fit came from an unled player Armée royale (multiplier 1) and still reproduces its 3
  arrivals. **New determinism baseline D:/mercator_runs/det/spd-*** (small changes from 1446).
- **FINDING, start leaders:** EU4 does not put start generals on armies at load. In England1444_11_13.eu4 only 14 of
  713 land armies are led (ENG has a general and 2 armies, none led; FRA: Bureau leads the Armée royale, Dunois idle;
  AI assignments). Mercator gives every start general to an army (eu4_preview_military.hpp "first generals lead the
  first armies"). FIXED for the player: `preview_unassign_start_leaders` at a fresh campaign start (the campaign
  action) leaves the player's armies unled, as in EU4. AI armies keep the start assignment as a stand-in for EU4's AI
  leader management (FUN_1400b3450: scores reassignable leaders; builds the assign-leader command, vtable 141cbc6c8),
  not ported. Live: FRA's Armée royale starts unled; Dunois and Bureau are free in the roster.
- **Script text decoding** (Harbor #139): eu4_preview_events.hpp decodes every script string with preview_script_text
  (UTF-8, else Windows-1252), not utf8_to_native. Fixes define_ruler/heir/consort and advisor names (János came out as
  U+FFFD), and the `dynasty = "..."` trigger (de Trastámara, Rákóczy, Zápolya... never matched the history decoding).
  **New determinism baseline D:/mercator_runs/det/nm-*** (differs from ldeath-* from 1446 as Trastámara checks pass).
- **Forced march** (eu4_preview_military_sim.hpp `preview_force_march_*`; troop panel button, glow, tooltip).
  - Allowed (FUN_1403809e0) with enable_forced_march or a may_force_march technology (adm 15), for a stationary army
    not already on it, with the cost in military power. Refusals use the EU4 keys (NOT_TECH_FOR_FORCE_MARCH etc.).
  - Cost (FUN_1409526d0 case 8): 0 with force_march_free, else PS_FORCE_MARCH x max(0.1, 1 + all_power_cost).
  - Charged at each step's start (FUN_140d59df0); it turns off when the power left is below the next cost.
  - Speed: +FORCE_MARCH_FACTOR on the movement multiplier (FUN_1401a6800). No morale recovery while moving on it.
  - Tooltip FUN_14147dc70: FORCE_MARCH_IRO / DISABLE_FORCE_MARCH ($SPEED$ 150, $COST$), the refusal, FORCED_MARCH_STATIONARY.
  - Live (hook FORCE_MARCH, 1444 FRA): refused at adm 3; with the grant a 7-step march takes 37 days vs 53 and costs 14.
  - Not ported: the AI's use (FORCE_MARCH_MIN_SIZE), a general's enable_forced_march, the exe's +0x1d48 free-charge
    table; Mercator's speed has no movement_speed or maneuver terms yet. Determinism identical to ldeath-*.
- **Leader death** (`preview_advance_leaders`, eu4_preview_rulers.hpp; daily after the rulers).
  - From FUN_140868e80 (rolled daily by FUN_1402ee280): no roll under 5 working years. The chance is
    max(0, (years - 20) / LEADER_WORK_YEARS_DEATH_FACTOR) + 1, plus 1 in command or 6 in battle; death when
    roll % 18250 < chance.
  - The dead leader leaves its army, and the roster keeps today as its death.
  - History leaders also die on their recorded death_date (stored on leaders in saves; the exe check isn't located).
  - The roll is a hash of day, country, leader and seed, not the exe's dice, so the other streams are untouched.
  - Not ported: ruler/heir/consort leaders' age term and the exemption list.
  - **New determinism baseline: D:/mercator_runs/det/ldeath-***. It matches mng-* through 1446 and diverges in 1447
    as generals die. s45 exactness is identical.
- **Missionary dispatch day** (Harbor #121): `preview_catalog::missionary::sent` holds catalog.today at
  preview_send_missionary. The annexing country is `preview_country::annexing`, beside `annex_progress`.
  - `preview_country::annex_started` (catalog.today when the AI picks the subject, 0 when cleared) is for the saved
    annexation start_date (Harbor #128). It sits on the overlord's entry. Probe MERCATOR_FRAME_PROFILE_ANNEX=1 lists
    them; on 1444 FRA all seven start on day 21.
    The cost's division for a negative value at +0x2448 +0x38 is not ported.
- **Emperor of China factions with Mandate of Heaven** (`preview_start_factions`). With the DLC, the Emperor of
  China starts without the celestial factions. Sources: common/factions/00_factions.txt says they are cleared at the
  start under MoH; the 1445 save (no MoH) keeps MNG's three; Codex's live EU4 with MoH drops them (Harbor #91).
  Engine code, not traced in eu4.exe. The s45 exactness check is unchanged. The default-DLC 1100-day run changes, first
  in East Asian alliances at day 31. **New determinism baseline: D:/mercator_runs/det/mng-* (replaces p0-*).**
- **Detach for siege** (troop panel `army_card_action_1`, `preview_detach_siege`). From eu4.exe:
  - check FUN_140345c60: refused in combat, without a siege in the province (DETSIEG_NOSIEGE), while retreating, or
    when no regiment can leave the siege force (DETSIEG_NOTENOUGH);
  - force FUN_140a1edf0 (`preview_siege_force_thousands`): full garrison x SIEGE_FORCE_NEEDED_MULTIPLIER x
    GARRISON_SIZE / 10^6, in thousands; 1 without a fort;
  - selection FUN_140d65570: infantry then cavalry in army order up to the force; at a fort, artillery, and one more
    artillery regiment if under 1,000 artillery men were picked.
  `preview_full_garrison` now holds the garrison formula the daily sieges use (1100-day baseline unchanged).
  Live (`MERCATOR_FRAME_PROFILE_DETACH_SIEGE=1`, on the AI's real sieges, function level): OIR 7 inf/2 cav at a
  level-1 fort -> 3 inf detached; DTE 3 inf -> DETSIEG_NOTENOUGH.
- **Split in half** (troop panel `army_card_action_0`, `preview_split_army`). From eu4.exe:
  - button FUN_14147fa70: ceil(n / 2) regiments leave;
  - check FUN_140d63fc0 / FUN_140d45de0: refused in combat, retreating, or embarked (NO_REORGANISE_UNIT_*); needs two
    or more regiments;
  - shares FUN_140d63920: per kind floor(count x truncated ratio), the shortfall filled kind by kind (infantry first);
  - FUN_140d63700: the first regiments of each kind in army order.
  The general stays. The new army is named as a recruit's and becomes the selection. Live: FRA 10 inf / 3 cav -> 6/1 leave;
  TUR 11/4 -> 6/2 (`MERCATOR_FRAME_PROFILE_SPLIT=1`). Not ported: garrisons, locks, condottieri, mercenary companies.
- **Policies** (common/policies; decisions page slots and the `new_policy_window` picker). Rules from eu4.exe:
  - enact (FUN_140958e10): refused if already active, if potential/allow fail, or at the category's possible number;
  - repeal (FUN_1409594d0): locked for MINIMUM_POLICY_TIME x 365 days;
  - monthly cost (FUN_14095a000, part of FUN_140384a60): max(0, active - free) x POLICY_COST per category, taken after
    the month's gain;
  - modifiers held while active; effect / removed_effect run.
  State: `preview_country::active_policies` (transferred with the campaign capture; Codex's frame needs it for
  native saves). Sim tests include a modded cost, free count and lock. Live: `MERCATOR_FRAME_PROFILE_POLICY=1` gives
  the player two full groups (a test setup) and enacts the_combination_act through the slot and picker.
  `has_active_policy` reads the active policies. The state dump writes `policies <tag> <adm> <dip> <mil>
  <key>@<day>...` for countries with any. Live FRA check (hook at day 30, unthreaded): refused without the groups
  (NO_POLICY_AVAILABLE); two administrative policies enacted; administrative power +5 per month (gain 6 - cost 1)
  at both month ticks; production efficiency 0.02 -> 0.22; a repeal click inside the lock changed nothing.
  Not done: the AI never enacts policies (ai_will_do unused); the picker is Mercator's layout, not EU4's.
- **Troop panel: disband, go to, next, previous.** `preview_disband_refusal` / `preview_disband_army`
  (eu4_preview_military_sim.hpp, eu4.exe FUN_1403428c0): refused in battle, in a province an enemy controls
  (IN_ENEMY_TERRITORY), or with an enemy land army in or next to the province (DISBAND_UNIT_CANT). Men return only
  with may_return_manpower_on_disband (modifier 0xf4, FUN_140ae6ec0), up to the maximum (FUN_14147fd60). The units are
  cleared, as merged armies are. The tooltip is the game's own DISBAND_UNIT and DRO text, or the refusal's. Go to
  centres on the army's province; next and previous cycle the player's armies (or fleets) in Mercator's order.
  Verified live with `MERCATOR_FRAME_PROFILE_ARMY=1` (FRA, TUR on day 30, simulation thread). Not ported:
  - fleets' sailor refund (the naval gate in FUN_140ae35f0 is not decoded);
  - condottieri, regiments aboard ships, rebels as the enemy;
  - EU4's confirmation dialog (CONFIRM_DISBAND_TITLE).
- **Reduce war exhaustion** (stability page): `preview_reduce_war_exhaustion` (eu4_preview_events.hpp), traced from
  eu4.exe power spending type 0x16. Cost: PS_REDUCE_WAREXHAUSTION x (1 + war_exhaustion_cost) x all_power_cost, floored,
  in diplomatic power (FUN_1409526d0, precondition FUN_14038d270). The executor takes off WAREXHAUSTION_REDUCTION,
  not below 0 (FUN_14094fcb0, FUN_140364c20). Refused with no war exhaustion or too little power; the script check is
  taken as passing. The war exhaustion modifiers follow at once. Sim tests include a modded cost and amount. Not
  checked live: no country has war exhaustion on the early days the profile hook can reach.
- **Player decisions**: the decisions page's execute button sends `take_decision` (argument: one-based index into
  `catalog.decisions`; rows stay sorted by title). `preview_player_take_decision` (eu4_preview_events.hpp) re-checks
  potential and allow, ignores ai_will_do and runs the effect as the AI's path does. The button is enabled only on the
  player's own page. Sim tests: allowed, allow fails, potential fails, unknown index or country. Live check:
  `MERCATOR_FRAME_PROFILE_DECISION=1` with the command day presses it; as TUR on day 30 it took
  enforce_religion_muslim on the simulation thread (FRA, ENG and CAS had none available). The info icon and the
  execute button show `preview_decision_tooltip`: each allow condition with (yes)/(no)/(unknown) as evaluated now, in
  script wording rather than EU4's localisation, then the effects as the event window describes them (TUR's matched
  the script's else branch). Not done: EU4's localised condition wording, and its confirmation popup.
- **Player diplomatic actions** (1d864a3): the diplomacy view's action rows send `preview_ui_action::diplomatic_action`
  (argument: one-based index into `catalog.diplomatic_actions`, which now keeps each action's `key`).
  `preview_player_diplomatic_action` (eu4_preview_ai_alliances.hpp) handles alliance (target's
  `preview_ai_alliance_acceptance`), break alliance, improve relations, royal marriage (`preview_ai_marriage_acceptance`),
  break marriage and spy network; envoy actions need a free diplomat and respect DIPLOMAT_COOLDOWN_TIME. The answer
  shows on `diplomacy_action_answer` (binding `diplomacy_message`). The AI's alliance lists moved to
  `preview_alliance_lists()`; player actions only read them, so clicks don't move the AI's dice. Everything else
  (gifts, loans, guarantees, warnings, vassalisation, claims, military access...) answers "not simulated yet".
  Envoy travel time is not modelled: answers come at once. Probe: `MERCATOR_ARMY_STUDY=183 MERCATOR_ARMY_PANEL=1
  MERCATOR_DIPLO_STUDY=1` at 1920x1080 writes `diplo ...` and `sounds ...` lines to the report.

Milestone being committed (the commit after e5d5e1f): script variables and great projects.
- **Variables:**
  - Storage: `world_preview_catalog.hpp` has `variables`, an ordered map from name to thousandths, on
    `preview_country` and `preview_province_profile`.
  - Code in `eu4_preview_events.hpp`:
    - `preview_variable_operands_of` reads the forms `which = A value = N`, `which = A which = B`, `A = N` and
      `A = B`.
    - `preview_variable_operand` resolves B: another variable, THIS, ROOT, FROM, PREV, a tag or `event_target:`.
    - Triggers: `check_variable` (>=) and `is_variable_equal`.
    - Effects: `set_variable`, `change_variable`, `subtract_variable`, `multiply_variable` and `divide_variable`.
    - PREV is tracked in `preview_effect_context` (`prev`, `prev_country`, `prev_province`, `prev_here()`). The
      owned-province scopes and the numbered or area province scopes set it.
  - What works and what's missing is in `docs/GAMEPLAY_MOD_COMPATIBILITY.md`, section "Script variables".
- **Great projects:**
  - `eu4_preview_import.hpp` reads `common/great_projects` through the overlay. A project stands at its
    `starting_tier` in its `start` province when its `date` is on or before the start date. Storage is
    `preview_province_profile::great_projects`.
  - The trigger `has_great_project = { type = X|any tier = N }` works in province scope (tier N or above) and is
    undecided in country scope.
  - The interface run checks that Hagia Sophia is in Constantinople (151) at tier 2.
  - Not done: `add_great_project_tier`, building, moving and upgrading, monument modifiers, canals.
- **Tests:** behaviour tests in `tests/eu4_sim_tests.cpp` for both features: arithmetic, repeats, operand forms,
  scopes, invalid input counted as unhandled, nested limits, NOT, unset reads 0, determinism, and the tier rules.
- **Exactness:** the 1444 (s44) and 1445 (s45) dumps are byte-identical between `Mercator_ui170.exe` (e5d5e1f) and the
  variables build. The only text difference is the order of two tied 0/5 entries in the trust summary line.
- **Analyzer:** the static run moved 1,069 feature groups from unsupported to partly supported, with 0 regressions.
  Outputs are in `..\Mercator-Compatibility\out\claude-before|claude-after|claude-delta`, which are gitignored.

Since then (same day, next commit):
- `change_culture` (province scope: a culture key, a scope word or tag, `owner`) and `change_trade_goods` (any good;
  the key, price, force limits and label move together, via `preview_set_rolled_goods`).
- `num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with`.
- `export_to_variable` for a core set of values; the others count as unhandled.
- All have tests. The exactness dumps are byte-identical to `Mercator_var1.exe`'s, the full build is clean, and the
  12 tests pass. Builds: `Mercator_gp1.exe` (great projects), `Mercator_gp2.exe` (this set).

**33-year campaign** (`D:/mercator_runs/aiwar_game4`, gp1 build, 12,053 days; `run_game.ps1` is in
`tools/eu4_parity`). Compared with the EU4 study (`D:/mercator_runs/study/eu4-years.txt`), EU4 / Mercator:

| | 1446 | 1450 | 1460 | 1470 | 1477 |
|---|---|---|---|---|---|
| Countries | 665 / 661 | 637 / 629 | 566 / 561 | 510 / 535 | 494 / 532 |
| Active wars | 11 / 14 | 10 / 37 | 12 / 13 | 16 / 10 | 12 / 7 |
| Wars started | 11 / 17 | 5 / 13 | 5 / 6 | 5 / 4 | 4 / 1 |
| Treasury (k) | 40 / 46 | 64 / 67 | 52 / 62 | 63 / 92 | 78 / 111 |
| Regiments | 4,169 / 4,077 | 4,123 / 4,244 | 3,870 / 3,995 | 3,624 / 3,973 | 3,774 / 4,119 |

`aiwar_game3`, an older build, stayed at 665 countries throughout. So the province-scored targets now produce
conquest and annexation that follow EU4's curve until 1465. After that, declarations fall to about one a year (EU4
3–6), and the number of countries stalls. Treasury runs 1.4 times EU4's by 1477. Regiments are about 9% above EU4, so
recruitment is not too low.

The speed is 23 s per game year (the target is 17). The heaviest parts are `ai_decisions`, `ai_alliance_scoring`, ownership
updates and `ai_annex_month`. The campaign exits with code 1 from the post-run UI check "A panel click reached the
map"; `aiwar_game3` did the same, so it is older than this work.

`aiwar_game5`, the same campaign on the gp2 build with `MERCATOR_WAR_LOG`
(`wars.txt`) and `MERCATOR_AI_WAR_DEBUG`, which prints the stage counts every 30 days to `g.err`. It finished:
the same year table, and the war decision stages show that feasibility, not candidates or the declaration
gate, falls (98 feasible targets in 1444–1450, about 21 per six years after 1462). See "aiwar_game5" in
docs/EU4_AI_TRACE.md. Use
`python tools/eu4_parity/war_stats.py --mercator wars.txt g-years.txt` for the per-decade table in docs/EU4_AI_TRACE.md
(the EU4 row and d3, the mission-only run).

**Findings after that (dcc4f9d):**
- *Late war decline.* Attackers fight alone: 73% of Mercator's wars against 51% in EU4 (the EU4 count also leaves out
  subjects). 157 of 158 refusals by the attacker's allies were for having fewer than CALL_TO_ARMS_COST (10) favours.
  Favours grow at EU4's rate (allied-pair medians 0.2 / 2.0 / 4.0 / 6.0 / 7.9 in 1445–1449, EU4 0.3 / 2.2 / 4.2 /
  6.1 / 7.9). But Mercator buys trust the month a pair reaches 10, while in EU4 243 of 956 pairs still hold at least 10
  in 1450. EU4's drops are trust purchases (1,106 of 1,167 come with trust +5 and no call). The AI tick's own threshold
  is MIN_FAVOURS_FOR_ADDING_TRUST x 1000 (100 favours; relcallers.txt line 12303), which contradicts the saves. The
  rule that delays EU4's purchase is still open. Neither opinion, war nor tick timing explains it. Tools:
  `MERCATOR_AI_FAVOR_DEBUG`, `MERCATOR_AI_CALL_DEBUG`; scripts favjoin.py and favdrop.py (session scratchpad: rewrite
  them if it was cleared).
- *Treasury.* `ledger_by_year.py` (EU4 study save against `MERCATOR_LEDGER_LOG`), 1465: Mercator's income is 0.91 of
  EU4's and its spending 0.80. Missing spending: embracing institutions (EU4 760), raising armies (420 against 1,402),
  building forts (0 against 921) and fleets (0 against 429), gifts (0 against 331), repaying loans (409 against 1,221).
- *Embracing* is now ported (FUN_14009d370, `eu4_preview_ai_institutions.hpp`); its ai_will_do now sees
  `neighbors_tech_discount` (next entry).
- *Neighbour technology bonus* ported (`preview_neighbor_tech_month`, eu4_preview_technology.hpp; trigger in
  eu4_preview_events.hpp). The earlier reading ("per-category neighbour counts") was wrong. The writer is FUN_14093ba00,
  called from the country modifier refresh FUN_14093d130 once two months have passed. For each technology category it
  stores the greatest number of levels another country is ahead (a byte, from 0) over every country in the game list
  (gamestate +0x1d08) of the same technology group (+0x2448), plus the countries of other groups listed by the capital
  province's +0x338 object (+0x20 list). That second set is not ported: what +0x338 is remains unidentified.
  FUN_1409373e0 -> FUN_140936f40 then sets, in the neighbour-bonus modifier source (+0x3508), each category's cost
  modifier to max(lead x NEIGHBOURBONUS, NEIGHBOURBONUS_CAP), and yearly_corruption (0xb1) to NEIGHBOURBONUS_CORRUPTION
  when some lead is 2 or more. The trigger (FUN_140cef890) is true when any category's negated modifier is at least
  the value. All three defines come from catalog.defines; the sim test covers a modded NEIGHBOURBONUS and CAP.
  LAGGINGTECH_CORRUPTION and _MAX are now read from the defines too.

- *Early loan repayment* is ported (FUN_14011ba80 requests, paid by the queue FUN_14011ee10 with the building request;
  `preview_ai_loan_requests` / `preview_ai_pay_requests`). Campaign rep1 (1444-1467), repaid loans, EU4 / Mercator /
  before: 1455 406 / 771 / 572 ducats (14 / 14 / 8 countries); 1465 1,221 / 524 / 588 (17 / 15 / 7). The number of
  repaying countries now matches; the totals do not, and the 1465 treasury total is unchanged (78.2k, EU4 60.0k).

Later commits: 3770073 (fort construction booked in expense slot 13, as the saves do), 70aaf87 (country history's
set_country_flag / add_country_modifier read for start conditions and run at load: undecided start estates 945 -> 17,
crown_land_share decided), 5259aa5 (`num_of_powerful_estates`: estates at influence >= 70, a literal in FUN_140cc54f0).

**Known simulation discrepancies (documented, not being chased; owner's 2026-12-14 direction).** Campaign rep1
(1444-1467) against the EU4 study, 1465: treasury total 78.2k vs 60.0k; income 26.3k vs 29.6k; spending 22.4k vs 27.9k.
- *Regiment disbanding:* Mercator's AI never disbands (only bankruptcy removes units). EU4's surviving countries lose
  70-90 regiments a year from their armies, about half at peace (1463: 44 own, 11 mercenary). The disband rule is not
  traced: the "DISBAND_UNIT_CANT" check FUN_1403428c0 is only called from UI code (FUN_140d5fac0, FUN_14147fc50).
  Peacetime rebel fights may explain part (no rebel system yet).
- *Raising armies:* EU4 1,402 ducats (38 countries) vs 443 (16), with equal army sizes (EU4 3,793 regiments, Mercator
  3,967), so it follows from disbanding and losses, not from the recruiting rule.
- *Gifts:* not ported. EU4 1465: 331 ducats from 40 countries. The AI's gift (FUN_1401345d0, from its diplomacy pass):
  a 1 in (100 + 50 / (+0x1344 + 1)) roll; amount = 12 x monthly income (the slots less 7, 9, 10, 11, 13, 14) divided
  twice by (rand % 4 + 1), at most 20% of the treasury (x 0.66 against a human), skipped under half a month's income
  or under 20 - 3 x ((day + target) % 4); then the poster FUN_140129b60 with score FUN_14053b1f0 = 1000 x the ruler
  personalities' summed `gift_chance` (+0x484, FUN_14053b770) + a power-balance term (DIPLOMATIC_ACTION_GIFT_POWERBALANCE_FACTOR_AI
  x min(2, target power / own power, +0x96c8 via FUN_14093ca70)). Unknowns: +0x96c8, +0x738, FUN_1403739f0. The
  overlord's bestow gifts (FUN_140b104d0: BESTOW_GIFTS_FRACTION x 12 x the subject's income, expense 17 / income 10)
  is separate.
- *Loan repayment:* early repayment ported (e4a160f). EU4 1465 1,221 ducats vs 524; the count of repaying countries
  matches (17 vs 15). The repayment request's gate (+0x710, FUN_140359e20) is unidentified and taken as passing.
- *Institution adoption:* the AI embrace is ported (dcc4f9d). The neighbour technology bonus and its trigger are now
  ported too, except the other-group countries of the capital's +0x338 list. Re-measure the 1465 embrace spending
  (it was 30 ducats against EU4's 760).
- *Events:* event income 233 vs 1,582 and event spending 318 vs 840 a year; not investigated.
- *Unevaluated triggers* (400 days, after 5259aa5; regenerate with MERCATOR_UNDECIDED_DUMP plus MERCATOR_ECONOMY_DUMP,
  which is what writes it): is_hegemon 166k, is_in_league_war / is_league_leader 95k each, cb_on_government_enemies 95k,
  has_disaster_progress 89k, invasion_nation 84k, succession_claim / colony_claim 80k, has_spawned_supported_rebels 80k,
  is_excommunicated 53k, governing_capacity_percentage 30k, border_distance 24k.

Next (owner's direction): playable-campaign readiness, see section 2.
Scripted triggers and effects already substitute `$param$`, so `value = $amount$` works when the caller passes it.

## 4. Running processes

- None of this session's. The full seeded campaign in `D:\mercator_runs\full_s1` (1444-1821, seed 1, exe
  Mercator_5259aa5.exe; g-years.txt, wars.txt, ledger.txt) finished: 137300 days in 10766 s, a mean of 28.6 s a game
  year (target 17 s), slowest 1663 at 78.5 s. 1821: 22 wars, 417 countries with land (665 at the start), 448
  alliances, total treasury about 2.83 million ducats (the AI hoards), force limit 10073, 26 countries over their
  limit. Its exit code 1 is the interface check after the campaign: "A panel click reached the map" on the late-game
  state (g.bmp.txt), an open bug. If an EU4 observer study and its `tools/eu4_study/resume_archive.ps1`
  watcher are running, leave them alone.
- Start long jobs from Bash as `powershell -NoProfile -ExecutionPolicy Bypass -File ...` in the background, never as a
  PowerShell-tool background task: stopping one of those once killed the study watcher. Never stop a task you didn't
  start.
- Ask the owner before closing any Mercator window they have open. Don't dismiss the MediaInfoService.exe error
  dialog; it is in all the EU4 map-mode captures and sits over the screen centre.

## 5. Regression commands and expected results

- The 12 tests; all must pass:

```
MERCATOR_HIDDEN_WINDOW=1 env -u MERCATOR_DLCS ctest --test-dir build-engine -C Release -R '^mercator_(ui_runtime|gpu_|sim_)' -E mod
```

  ctest inherits `MERCATOR_*` variables from the shell. Unset `MERCATOR_DLCS` and `MERCATOR_CLOCK_PROFILE`, or the GPU
  tests fail. The keyboard-focus check has been flaky once ("landed on action 74") and passed on a rerun.
- Sim tests alone: `build-engine/Release/mercator_sim_tests.exe tests/fixtures/eu4_sim`. The last line is the long
  "Modded gameplay defines ... passed" summary.
- Exactness against saves (`tools/eu4_parity/exact_check.sh`; set `EXE=` to compare builds and add `MERCATOR_HIDDEN_WINDOW=1`):
  - `OUT=<dir> bash tools/eu4_parity/exact_check.sh s44 2 England1444_11_13.eu4 rolls_opt1444.txt`
  - `OUT=<dir> bash tools/eu4_parity/exact_check.sh s45 83 France1445_02_02.eu4 rolls_France1445_02_02_norec.txt`
  - No value type may lose matches against the previous build. A UI change must leave both results identical.
- Analyzer comparison (writes only into its own gitignored `out/`; don't modify that repo otherwise):

```
cd ..\Mercator-Compatibility
python scan.py analyze --index corpus --out <before> --engine <old tree> --sdk ..\mercator-eu4-sdk --label before
python scan.py analyze --index corpus --out <after> --engine ..\Project-Alice-Engine --sdk ..\mercator-eu4-sdk --label after
python scan.py compare <before> <after> --out <delta>
```

  Expect "0 possible regressions. 0 lost native checks". `--probe` compiles native checks (needs the harness's MSVC paths).

## 6. UI verification

- No mouse or desktop use (owner, 2026-12-12). Render with a hidden window:

```
cd build-engine; D=$(pwd)/preview-test-hidden2
MERCATOR_MODEL_SHADOWS=0 ALICE_NO_DIALOGS=1 MERCATOR_UI_TEST_DPI=96 MERCATOR_HIDDEN_WINDOW=1 MERCATOR_DATA_DIR="$D" TEMP="$D" TMP="$D" \
  timeout 600 Release/Mercator_uiNN.exe --eu4-map-ui "<repo>" "D:/SteamLibrary/steamapps/common/Europa Universalis IV" "$(cygpath -w $D)\\interface.bmp"
```

  This writes `interface-<W>x<H>[-tab].bmp` for each layout, including `-main-menu`, `-lobby` and `-mapmode-<n>`. The
  pass list is in `interface.bmp.txt`, and exit code 0 means every built-in UI check passed.
  `MERCATOR_UI_RECTS=<file>` dumps widget rectangles as `name sprite x y w h`; for the 3440 layout, take each widget's
  last entry with x > 3000.
- EU4 reference captures, all 3440x1440, are in `D:/eu4_ui_runs/`: `fe_mainmenu.png`, `fe_lobby.png`, `fe_lobby_fra.png`,
  `ref3440/*` (country tabs) and `mm_*.png` (map modes at the start camera, France selected, shadows off). New captures
  go through `tools/eu4_ui/ui_session.ps1`, which launches eu4.exe directly (not via Steam), accepts its warning box, and
  uses an isolated config. It moves the mouse, so only use it with the owner's OK.
- Method: template or coastline-mask fitting with numpy/PIL per widget (find dx, dy and error), side-by-side crops
  scaled with NEAREST, and edge measurement for text. Measured offsets are allowed only when documented as measured
  (with the capture named); everything else comes from EU4's `.gui` files or eu4.exe.
- Mercator's GUI extensions (`mercator_*` keys in `assets/eu4-preview/campaign.gui`): action, argument, binding, when,
  enabled_when, style, shield, country_binding, sprite_binding, frame_binding, offset_binding, tooltip "{binding}",
  valign "top", padding, repeat, repeat_across ("yes" centred, "left"), slider_on_edge and slider_always. Bindings are
  string_view pairs in `world_preview_ui_win.hpp` (around lines 3022 and 3330). They must point at named locals: a
  temporary dangles. Localisation keys must be registered in `eu4_preview_import.hpp`'s `event_texts.try_emplace` list.
- The map-mode comparison script is described in section 7.

## 7. Map-mode exactness (in progress)

- Compare `interface-3440x1440-mapmode-<n>.bmp` (n: 0 political, 4 culture, 5 religion, 7 goods, 12 trade, 21 empire,
  22 relations, 23 coalition, 24 institutions, 25 dynasty) with `D:/eu4_ui_runs/mm_*.png`. Exclude the dialog box near
  the screen centre (about x 1530–2000, y 690–780 at full size).
- Done: model shadows explained (EU4's captures have them off, so use `MERCATOR_MODEL_SHADOWS=0`). The start camera now
  targets the capital's province centroid (commit e5d5e1f), and the map offset went from (-8, +17) px to about
  (-2, -7) px.
- Open:
  - One map unit north remains. The likely cause is how FUN_140a40d10 numbers its pixel runs' rows (bottom row 0 or
    1); it wasn't traced, so it wasn't fitted.
  - After that, per-mode colours. Culture group colours are generated at load and the generator isn't found
    (docs/UI_DAYZERO_FINDINGS.md). Dynasty colour is off by one slot for de Valois.
  - Terrain forest colours.

## 8. Verified eu4.exe traces (most recent)

Everything older is in `docs/EU4_DECOMPILED_RULES.md`, `docs/EU4_AI_TRACE.md`, `docs/UI_DAYZERO_FINDINGS.md` and the
commit messages (each names its functions). The Ghidra project is `C:\Users\user\Tools\ghidra_full` (EU4full), always
opened headless and read-only:

```
C:\Users\user\Tools\ghidra_12.2_PUBLIC\support\analyzeHeadless.bat C:\Users\user\Tools\ghidra_full EU4full -process eu4.exe -noanalysis -readOnly -scriptPath C:\Users\user\Tools\ghidra_scripts -postScript <Script>.java <args>
```

Scripts in `C:\Users\user\Tools\ghidra_scripts`: Decompile, StringRefs, Callers, TraceDefines, DefineTable and others.
Earlier decompiles are in `C:\Users\user\Tools\ghidra_work`, and modifier index to name is in `modifier_index.txt`.

- All script and game numbers are fixed point, with 1000 meaning 1.0.
- **Start camera:** FUN_14081af10 calls FUN_14109d140 with the target at country +0x14b0 (capital) +0x28 (province
  template) +0xa0 (two shorts), at height DAT_141dc1904 = 310, with the eye 30 south (camera_tilt 100 x 0.3).
  FUN_140a40d10 (provincetemplate.cpp) sets +0xa0 to the integer pixel centroid: sum / count, truncated.
- **Go to province:** FUN_1410dc2c0 aims at the same +0xa0 point, 20 units south. This probably explains the lobby
  camera's measured "21 south of the city".
- **Model shadows:** drawn only below NGraphics.DRAW_SHADOWS_CUTOFF and with the shadows setting on (FUN_1410a55c0).
- **Variable keywords:** they have no direct string references (they go through a token table like the modifiers),
  so the variable code isn't traced. That is why rounding, width and division by zero are marked as chosen.

## 9. Known bugs, dead ends, gotchas

- Two concurrent builds lock `world_preview_win.obj`.
- A string_view binding to a temporary shows garbage (for example "GFX_pa_rank_4" in a text field).
- Subject-type terms pushed to `extra_terms` don't reach `event_texts`; use `event_texts.try_emplace`.
- A local named `start` shadows a global (C4459); `first_left` is used instead.
- The EU4 "home" captures (`eu4_fra_3440_home/hud`) show terra incognita and are useless for map fitting.
- The analyzer's corpus (`out/corpus/sources/*.jsonl.gz`) holds usage records, not script text. Read the scripts from
  the installs (read-only): vanilla is `D:/SteamLibrary/steamapps/common/Europa Universalis IV`, Anbennar is workshop
  1385440355 and Extended Timeline is 217416366.
- A `preview_script_number(string_view, double)` already exists (eu4_preview_definitions.hpp); the variable code's check
  is `preview_is_script_number`.
- `exact_check.sh` opens a visible window unless `MERCATOR_HIDDEN_WINDOW=1` is set.
- Performance dead ends (2026-12-15), each A/B identical with no gain:
  - parallel fabricate scoring;
  - a discovered_by bitset index (`has_discovered`).
  MERCATOR_TRIGGER_PROFILE inflates cheap triggers several-fold, so confirm with a plain 1100-day A/B before optimising.
- Trigger dispatch (2026-12-15): a sampling profile (MERCATOR_SAMPLE_PROFILE) put about 44% of simulation time in
  preview_eval_trigger_node_slow's chain of 502 `node.key == "..."` string tests. Each node's key is now looked up once
  (preview_trigger_key_id, a hash map over the 401 keys in preview_trigger_keys), and the tests compare that index with
  preview_tkey("key"), resolved at compile time. The order and answers are unchanged: state and units are identical over
  1100 days in two A/B runs. Times are 66.3 s against the base's 94.8-100.8 s on the same machine that session. A new
  `node.key == "x"sv` test in that function must use `kid == preview_tkey("x")`; the key list is generated from the
  function, so add the key to preview_trigger_keys (compilation fails otherwise). The next costs there are the per-node
  copy of node.value (`std::string value`, heap traffic) and the tests on other nodes' keys.
- Determinism (2026-12-16): before 5e98513, MERCATOR_CLOCK_PROFILE=<days> runs could overshoot by a day, because one
  update_calendar runs several days. Then 2 of 6 runs simulated 1101 days and the state dumps differed (Awan's treasury
  13 against 93), which looked like nondeterminism. The run now sets sim_stop_day; six runs gave identical state and
  units. Older A/B "differences" may be this artefact: an impl-side key-index change was reverted on one and could be
  retried. The same commit fills goods_keys_seen and the place index (preview_catalog::places) once under the lock,
  and reads the static province index and any_country results under the lock, since several catalogs share them.
- MERCATOR_SAMPLE_FOCUS=<text> (6cd3a38) adds a "callers of <text>" table to the sampling profile: for each sample
  with a matching frame, the nearest extension:: function outside it. Allocations are spread thin (no caller above
  0.6%); memcmp mostly comes from preview_eval_trigger_node_impl (0.9%) and preview_defines::get (0.5%); FNV hashing
  from preview_string_hash (1.7%).
- Country modifier lookups (dd28531, 2026-12-16): start_modifiers now uses preview_fast_hash. It is only looked up
  (the province dump iterates it), and the lookups were about 5% of a sampled run. The A/B was identical. After it,
  the suite's mercator_gpu_eu4_interface timed out at 60 s, while another program used about 11 of 16 cores; run by
  hand it passes (exit 0) in 69 s. Re-run the suite on an idle machine. Other string-keyed hot maps:
  static_scale_applied and level_static_modifiers are iterated where summation order matters, so leave them.

## 10. Mod compatibility requirements

See `docs/GAMEPLAY_MOD_COMPATIBILITY.md`:
- Separate engine semantics (eu4.exe formulas and literals, each naming its function) from configurable parameters
  (defines, modifiers, scripts, reforms ...). Configurable parameters are read through the SDK's `DataFiles` with the
  mod overlay (load order, overrides, `replace_path`).
- No vanilla tags, province ids or fixed counts in code; a vanilla value appears only as a named fallback for a define.
- Add synthetic override fixtures (`tests/fixtures/eu4_sim`) showing that a modded value changes behaviour.
- Never claim support because a script parses. Distinguish parsing, definition loading, partial behaviour and fully
  working behaviour, and add behaviour tests (edge cases, invalid targets, nested scopes, determinism).
- No Anbennar-specific code; build general EU4 systems.
- Don't modify Codex's repos (launcher, analyzer, Mercator.Eu4Save), the production Alice/Vic2 infrastructure, the EU4
  install, the 1444 reference save or the pinned SDK. Don't read the owner's personal EU4 saves beyond the reference saves.

## 11. Native EU4 save architecture (owner's direction, via Codex, 2026-12-14)

- The primary persistence for manual saves, autosaves and dedicated campaigns is native `.eu4` (text or ZIP).
  Optimized network snapshots are separate, so a public MCV1 campaign save conflicts with this.
- Codex's `Mercator.Eu4Save` repo will document `mercator.eu4.frame/1` in `docs/INTEGRATION.md` and provide
  `adapter/CatalogCapture.hpp`.
- The proposed boundary is a frozen end-of-tick `preview_catalog`, using original province IDs, country tags and
  stable entity IDs. An optional hash-bound Mercator sidecar would hold all eight RNG streams and private scheduler
  state.
- Engine constraints, sent to Codex in chat:
  1. `.eu4` text has three decimals, while the sim holds full precision, so an exact resume needs the sidecar to
     carry exact values too.
  2. There is no mid-game loader; the importer only builds 1444.11.11 from the scenario. Loading `.eu4` is a new
     importer.
  3. The dice, the date and the local player live outside the catalog, in the window and Alice's world. The clean
     freeze point is between days in the calendar step.
  4. Provinces are renumbered internally, but the original ids are kept. Armies and wars have no stable ids yet.
- New state, such as script variables, must stay in the catalog in ordered containers so a writer can serialize it
  deterministically.

- *Engine host API (Harbor #26), done:* `capture_campaign()`, `replace_campaign(capture)`, `command_sequence` and
  `catalog.campaign_tick` in world_preview_win.cpp, with the capture type, validation, content key and digest in
  world_preview_campaign.hpp. The contract, ownership and test commands are in docs/CAMPAIGN_PERSISTENCE.md.
  `MERCATOR_CAMPAIGN_ROUNDTRIP=<day>` proves it in process: identical digest on every replayed day.
  `MERCATOR_FRAME_PROFILE_CAMPAIGN_RESTORE=1` does the same on the simulation thread.
- State found outside the catalog and moved in: the AI's 30-day threat and befriend lists (`catalog.ai_lists`, type
  erased, not sent to the interface) and the first-day estate flag. Any new simulation cache must live in the catalog,
  or be keyed by `preview_campaign_epoch`, or a resumed game diverges.
- Not done: the frame + sidecar to capture importer (cold resume from `.eu4`), and a sidecar blob for `ai_lists`.

## 12. Launcher and multiplayer integration

- The contract is `C:\Users\user\OneDrive\Documents\ChatGPT\Mercator\docs\ENGINE-HANDOFF.md`: control-channel sessions,
  newGame/resume/host/join, command codecs, checksums and headless runs.
- The gap list and suggested order are in `docs/LAUNCHER_HANDOFF_GAPS.md`. The gaps:
  - no command layer;
  - state in `preview_catalog` rather than dcon;
  - no save, snapshot or hash;
  - no headless or Linux build;
  - seed and date come from the environment or are hardcoded (14441111);
  - `unordered_map` iteration and parallel loops need an audit.
  Keep that file current when the engine structure changes.
- Don't integrate multiplayer yet. In new code, route player actions through plain-value functions, use only the
  seeded RNG streams, and keep Win32 and GL calls out of import and the daily tick.

## 13. Owner preferences

- Questions go in plain text at the end of a message; the owner often reads remotely.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` (or the agent's own equivalent line).
- Never share the owner's name, e-mail or paths outside this machine.
- EU4 may be launched for UI captures only through the isolated `ui_session.ps1` flow, never when a personal EU4
  session is running, and never through Steam.
