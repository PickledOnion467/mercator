# Gameplay mod compatibility

Mercator's simulation is meant to run any valid EU4 mod, not only the base game. This page records how gameplay
parameters reach the simulation, how that is tested, and what is still tied to the base game.

## Engine semantics and configurable parameters

- **Engine semantics** are what eu4.exe itself fixes: formulas, the order of calculations, rounding, and constants
  compiled into the executable. Mercator ports them from the decompiled eu4.exe and names the function in a comment.
  Examples: favours accrue as (1000 + r) / 12 thousandths a month (FUN_1402f8900); there are eight historical lucky
  nations (FUN_140761d20, `iVar26 = 8`); a claim costs at most 90 points.
- **Configurable parameters** are anything EU4 reads from the game files: defines, static modifiers, triggers, ideas,
  reforms, casus belli and so on. Mercator reads these through the SDK's `DataFiles`, which applies the mod overlay:
  load order, same-name overrides and `replace_path`. A base-game value may appear in code only as the fallback for a
  file that lacks it, and the comment beside it names the namespace and the define.

## Defines

`read_preview_defines` (`src/extension/eu4_preview_definitions.hpp`) reads `common/defines.lua`, then every
`common/defines/*.lua` in layer and file order. `difficulty_*.lua` files apply only for their own difficulty. The
table itself is `preview_defines` in `src/extension/eu4_preview_defines.hpp`:
- keys have the form `NAMESPACE.NAME`;
- a later assignment wins;
- `--` and `--[[ ]]` comments are skipped;
- values can be numbers or `yes`/`no`/`true`/`false`;
- strings (dates) are skipped.

The import stores the table in `catalog.defines`. `MERCATOR_DEFINES_DUMP=<file>` writes it out as resolved. Against an
independent parse of the base game's `defines.lua`, all 2,417 numeric defines are present and equal.

These values now come from the table:
- favours: `NDiplomacy.INCREASE_TRUST_COST` and `INCREASE_TRUST_AMOUNT`;
- claim fabrication: `FABRICATE_CLAIM_COST`, `FABRICATE_CLAIM_COST_MODIFIER_PER_CLAIM`, `DIPLOMAT_SPEED`,
  `NCountry.CLAIM_LOSE`, `NAI.DIPLOMATIC_ACTION_FABRICATE_CLAIM_*` and `NAI.PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD`;
- war planning: `NAI.AGGRESSIVENESS`, `AGGRESSIVENESS_BONUS_EASY_WAR`, `DIPLOMATIC_INTEREST_DISTANCE` and
  `NCountry.OVERSEAS_DISTANCE`;
- calls to arms: `NAI.CONQUEST_INTEREST_DISTANCE` and `NCountry.MIN/MAX_LIBERTY_DESIRE`;
- peace willingness: every `NAI.PEACE_*` term `preview_ai_war_enthusiasm` uses, and `PEACE_INCONCLUSIVE_THRESHOLD`;
- annexation: `NDiplomacy.DIPLOANNEX_LIBERTY_THRESHOLD` and `INTEGRATE_VASSAL_MIN_YEARS`;
- the AI's peace demands: `NAI.PEACE_TERMS_BASE_SCORE`, `PEACE_TERMS_CB_MULT`, every `NAI.PEACE_TERMS_PROVINCE_*`
  factor, `GOVERNING_CAPACITY_OVER_PERCENTAGE_TOLERATED`, `NDiplomacy.OVEREXTENSION_THRESHOLD` and `MAX_WARSCORE`;
- attitudes: `NCountry.HIGH_LIBERTY_DESIRE`;
- development: `NCountry.PS_IMPROVE_PROVINCE_BASE` (the cost of a point, and the AI's development score), and the AI's
  `NAI.DEVELOPMENT_CAP_BASE` / `DEVELOPMENT_CAP_MULT`;
- the AI's budget: `NAI.MAX_SAVINGS`, `INCOME_SAVINGS_FRACTION` and `FIRE_ADVISOR_LOAN_REQUIREMENT` (the saver test).
  The land and navy funds' cap of 48 x the monthly income is a literal in eu4.exe (`FUN_14018e7f0`), not a define;
- garrison size, base combat width, the strong trade-company limit and the number of colonial nations. These
  previously read `defines.lua` alone, so a mod's `common/defines/` overrides never reached them.

## Other gameplay data read from files

- **Lucky nations** come from `common/historial_lucky.txt`. EU4 takes the candidates in file order and skips any
  that do not exist, any played country, and any whose trigger fails, until eight are lucky. Each gets the static
  modifier `luck`. The base game had a hardcoded list of eight tags; that list is removed.
  - The pick happens once the player is known, or a comparison run's save player.
  - The two monthly updates of EU4's setup get luck's added recovery.
  - The day-zero check reads the save's own `luck=yes` (`save_state.py` writes `c TAG luck 0|1`).
- **The Curia controller** (`is_papal_controller`) is the religions' `papal_tag`; the code no longer names `PAP`.
- **Mission trees.** Series come from `missions/`; a potential's `name = yes / no` is decided by the body of the
  scripted trigger of that name in `common/scripted_triggers` (both through the overlay), and `is_emperor` from
  `history/diplomacy`'s last `emperor`. A later-loaded generic series takes its slot before an earlier one, so a mod's
  regional series overrides `00_Generic_missions.txt` without replacing it. The selection test changes the series
  when a mod's scripted trigger changes.

## Regression fixtures

`mercator_sim_tests` (`tests/eu4_sim_tests.cpp`, fixtures in `tests/fixtures/eu4_sim`) builds a synthetic base game
and two mods, and runs the simulation steps under them without recompiling.

What the fixtures contain:
- the base game's `defines.lua` has nested tables, comments, a block comment that hides an assignment, a list value
  and a string value;
- the base game has a `difficulty_hard.lua`;
- one mod overrides values in `common/defines/`;
- a second mod sets `replace_path = "common/defines"`.

What the tests check:
- the values parsed for each layering, including the difficulty file and `replace_path`;
- that allied AI countries buy trust 5 points at a time after 61 months in the base game, but 7 points within 36 months
  under the mod (`INCREASE_TRUST_COST = 4`, `INCREASE_TRUST_AMOUNT = 7`);
- that the claim cost follows `FABRICATE_CLAIM_COST` (20 in the base game, 33 under the mod);
- the lucky-nation pick: file priority, triggers (`exists`, `is_year`, `NOT`, `OR`), the played country skipped, and a
  mod's own `historial_lucky.txt` replacing the list.
- the casus belli triggers: `claim = FROM` holds with a claim, `core_claim = FROM` only with a core;
- the AI's peace demands: of four occupied provinces (one adjacent, one claimed, one a core, one none of these), the
  base game's `PEACE_TERMS_PROVINCE_NO_INTEREST_MULT = 0` demands the claim and the core; the mod's 1 demands all four.
- the AI's development pick: a 9-development province costing the base qualifies at threshold 330 and not at 1000; the
  mod's `DEVELOPMENT_CAP_BASE = 2` and `DEVELOPMENT_CAP_MULT = 0` cap it out.

To confirm the tests catch a change, the mod's `INCREASE_TRUST_COST` was temporarily set back to 10, and the test
failed.

## Script variables

Scripts keep numbers in variables, by far the commonest script feature: the mod compatibility analyzer
(`Mercator-Compatibility`, commit a373993) counts 26,371 uses of `check_variable` and over 13,000 each of
`set_variable` and `change_variable` across vanilla and installed mods, 9,150 of the first in Anbennar alone.

**Working, with behavioural tests (`tests/eu4_sim_tests.cpp`):**
- Effects `set_variable`, `change_variable`, `subtract_variable`, `multiply_variable` and `divide_variable`, run in
  the scope they appear in. A province scope keeps the province's own variables; otherwise the country's are used.
- Triggers `check_variable` (at least) and `is_variable_equal`.
- The operand forms the game files use: `which = A value = N`, `which = A which = B`, and the short `A = N` / `A = B`.
  B is another variable of the same scope, or a scope word or tag naming a country whose own A is read: ROOT, FROM,
  THIS, a tag, `event_target:`, and PREV. PREV is known for province scopes entered from a country scope
  (`every_owned_province`, `capital_scope`, numbered and area scopes). Elsewhere it is unknown, and the effect is
  counted as unhandled.
- Values are whole thousandths: eu4.exe's fixed point, where 1000 means 1.0. Ten additions of 0.1 make exactly 1,
  multiplication and division truncate as integer arithmetic, and an unset variable reads 0. The values are stored
  in ordered maps (`preview_country::variables`, `preview_province_profile::variables`), so the results and the
  order they are walked in are the same on every machine.

**Not traced in eu4.exe** (chosen, and marked as such in the code): how literals with more than three decimals
round, the integer width and overflow, and division by zero (the variable is left unchanged).

**`export_to_variable`** (2,480 uses) works for these values:
- `trigger_value:always` (1) and `trigger_value:is_year`;
- a province's `development`, `base_tax`, `base_production` and `base_manpower`, with or without `trigger_value:`;
- a country's `total_development`, `treasury`, and the ruler's `ADM`, `DIP` and `MIL`, from this scope or from `who`.

Other values count as unhandled and leave the variable unchanged: `construction_progress` (405 uses, which needs
great-project building), opinion, trust, `modifier:`, culture and religion exports, and the `with` key.

**Missing:**
- The remaining `export_to_variable` values listed above.
- `$parameter$` operands inside scripted effects. These depend on parameter substitution.
- Province-scope PREV and other non-country PREV values.
- Mercator has no save format yet, so variables are not kept across save and load. They need to join the
  serialization interface in docs/LAUNCHER_HANDOFF_GAPS.md when that is built.
- Custom GUI scripts (`common/custom_gui`) that set variables do not run, because mod GUI actions are not wired.

## Province culture and trade goods

- **`change_culture`** (8,728 uses) works in province scope. It takes a culture key, ROOT, FROM, PREV, a tag or an
  event target (that country's primary culture), or `owner`. The province's culture key and map label change; the
  culture triggers read the key at once, while `any_province`'s culture index is rebuilt daily and sees the change
  from the next day. An unknown culture counts as unhandled.
- **`change_trade_goods`** (4,920 uses) works in province scope. It takes any good of `common/tradegoods`, including
  goods with no `chance` such as gold. The good's key, base price, land and naval force limits and label change
  together, through the same helper that rolls the unknown goods at the start. Production, trade value and goods
  produced use the new key at their next monthly pass.
- **`num_of_provinces_owned_or_owned_by_non_sovereign_subjects_with`** (9,392 uses) counts the country's provinces
  plus those of its subjects other than tributaries. This uses the same inferred meaning of "non-sovereign" as
  `country_or_non_sovereign_subject_holds`; it is not traced in eu4.exe.

All three have behaviour tests in `tests/eu4_sim_tests.cpp`.

## Great projects

`common/great_projects` is read through the mod overlay. A project stands from the start in its `start` province at
its `starting_tier` when its `date` is on or before the start date. A key defined again in a later file replaces the
earlier one; EU4's handling of duplicate keys here is not traced.

The trigger `has_great_project = { type = X tier = N }` (9,309 uses across the corpus) holds in a province scope
when a project of that key stands there at tier N or above. `type = any` matches any project, and leaving out the tier
means any tier. In a country scope it is undecided, and so is a `$param$` value.

Tested: the tier rules in the sim tests, and in the interface run vanilla's Hagia Sophia in Constantinople at tier 2.

Missing: `add_great_project_tier` and other tier changes, building, moving and upgrading projects, monument modifiers
and their conditions, canals, and the great projects map mode.

## Remaining base-game assumptions

- **161 define names appear in code but are never read from the table** (2026-12-11; 301 before the conversion
  pass). Most are named in comments about mechanics that are not ported yet (estate crownland wishes, missionaries,
  AE by development, the AI's combat-pip weights, heir claims, colonist time) or belong to the renderer and camera
  (NGraphics, NFrontend), which are outside the simulation. A literal still standing in for a ported rule is rare: the
  line scanner that pairs a define's value with a literal on the lines near its name went from 142 sites to 22, and the
  rest are listed in the next point. The full list is in the appendix. New code reads `catalog.defines`.
- **Literals kept on purpose.** `NMilitary.CAVALRY_SPEED` / `ARTILLERY_SPEED`: armies move at one speed
  (`INFANTRY_SPEED`; equal in the base game). The state view's suppression uses `INF_SUPPRESSION` for every regiment.
  `NEconomy.BANKRUPTCY_BUILDING_DESTRUCTION_THRESHOLD` and `NCountry.CORE_COLONY` belong to unported rules.
  `NMilitary.INSUFFICIENT_SUPPORT` (-1) only matches a sentinel. The AI budget's lower bounds (0.75 / 0.5 of the army
  fraction) and the blockade's 20% slower recruitment (a static modifier's values) are not yet read from files.
- **Engine-reserved tags.** `REB`, `PIR` and `NAT` (rebels, pirates, natives) are fixed by eu4.exe itself, so they are
  engine semantics.
- **Estate names.** Each estate privilege is matched to its estate by a prefix taken from a fixed list of base-game
  estates (`eu4_preview_import.hpp`). It should come from the `privileges` lists in `common/estates`. A mod estate whose
  name is not in that list gets no privileges.
- **Lucky-nation triggers.** Only `always`, `exists`, `is_year`, `NOT`, `AND` and `OR` are read. Any other trigger
  counts as false and is reported on stderr. EU4 checks the list again later in the game (for example, Spain takes
  over from Castile); Mercator chooses once. The random-lucky rule (`RANDOM_LUCKY_*`) is not modelled.
- **Fort models.** The map's fort table (`catalog.fort_levels`) takes 1 - 4 from the digits of `fort_15th` -
  `fort_18th` (`eu4_preview_buildings.hpp`); it only picks the city model now. Sieges read the province's own fort
  level (the buildings' and modifiers' `fort_level`, `capital_city`), so modded forts change garrisons and sieges, and
  the siege phase reads `SIEGE_WIN`, `SIEGE_MEMORY(_SCALED)`, `SIEGE_BONUS_*`, `SIEGE_GARRISON_SURRENDER`,
  `MAX_BREACH`, `SIEGE_DISEASE_IMPACT` and the modifiers `garrison_size`, `artillery_level_modifier`,
  `artillery_levels_available_vs_fort`, `siege_blockade_progress` (mod test: SIEGE_WIN 15 shortens sieges). The AI's building spender now leaves out the buildings marked `influencing_fort = yes`
  instead of the `fort_` key prefix; in vanilla that adds the native palisade, which also has the flag.
- **Alliance AI** (`eu4_preview_ai_alliances.hpp`). Every define it names is read from the overlay
  (PROPOSE / BREAK score, acceptance and personality multipliers, the rival and enemy ally penalties, too many
  relations, interest distance, MIN_RELATIONS_TO_ALLY, DIPLOMAT_COOLDOWN_TIME, BANKRUPTCY_DURATION);
  `mercator_sim_overrides` checks that a modded `DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT` and
  `MIN_RELATIONS_TO_ALLY` change the AI's offer. The term weights without a define (the +20 / +10 for no allies,
  the army and navy caps 20 and 10, the friendly-attitude bands) are eu4.exe literals in `FUN_14039d260` and
  `FUN_1400e7310`. The `ai_diplomat` personality is matched by name.
- **Rival AI** (`eu4_preview_ai_rivals.hpp`). NUM_POSSIBLE_RIVALS, CHANGE_RIVAL_YEARS (with the `rival_change_cost`
  modifier) and DIPLOMATIC_INTEREST_DISTANCE come from the overlay; whom a subject may rival is each subject type's
  `can_rival` block (`common/subject_types`, copy_from applied, `read_preview_subject_relation_rules`, which also
  loads can_fight / can_ally / can_marry for later use). `mercator_sim_overrides` checks a modded NUM_POSSIBLE_RIVALS
  and a mod's subject types (tributaries barred, fellow vassals allowed) against the base fixture. The score weights
  (1.33 per distance unit, 250 per opinion point, +400000 for a historical rival, x 1.25 for a kept rival, the
  strength windows 330 - 3000 / 400 - 2500 / 500 - 2000, the swap factor 4) are eu4.exe literals without defines.
  The threat list's half interest distance now reads the define too (it was a literal 150).
- **Royal marriages and improving relations** (`eu4_preview_ai_alliances.hpp`). The diplomatic pass's gates read
  FOREIGN_MINISTER_IGNORE_DISTANCE_BASE and FOREIGN_MINISTER_BASE_PROVINCE_COUNT; the marriage score reads
  DIPLOMATIC_ACTION_ROYAL_MARRIAGE_ACCEPTANCE_MULT, _NO_POWER_COST_RELATION_MULT, DIPLOMATIC_ACTION_PERSONALITY_MULT,
  DIPLOMATIC_ACTION_BREAK_SCORE and MARRIAGE_DESIRE_TOO_MANY_RELATIONS; the acceptance adds each ruler personality's
  `royal_marriage_acceptance` (common/ruler_personalities) and needs the governments' royal marriage flag and the
  subject types' `can_marry`. Improving relations reads DIPLOMATIC_ACTION_IMPROVE_RELATIONS_ALLY_FACTOR and the
  `improved_relation` opinion modifier's max, max_vassal and max_in_other_direction (common/opinion_modifiers).
  `mercator_sim_overrides` checks a modded marriage multiplier and the improvement's caps. Eu4.exe literals without
  defines: the acceptance's attitude and culture / religion / neighbour terms (+-20, +5), the distance / 10, the
  reputation x 5, the improve rate's 200000 / 5000 / 500 / 50, the 75 / 175 improvement thresholds and the
  ally-factor multiples by opinion (25 / 50 / 100).
- **Coalitions** (`eu4_preview_ai_coalitions.hpp`). AE_COALITION_THRESHOLD and the DIPLOMATIC_ACTION_COALITION_*
  factors come from the overlay; the coalition war is any cb_types entry with `coalition = yes` (cb_super_badboy in
  vanilla), its prerequisites evaluated as triggers (num_of_coalition_members, coalition_target, is_in_coalition_war,
  is_in_coalition, leads_coalition are now decided). `mercator_sim_overrides` checks a modded threshold against the
  outraged attitude. Eu4.exe literals: the base 200 / 100, the opinion limits -100 / 0 / 50, the current target's -10
  and x 1.5, the strength test's 0.749 and 3 countries, the allies' half strength.
- **Vassalization in peace** (`eu4_preview_ai_vassalize.hpp`). PEACE_TERMS_VASSAL_BASE_MULT, PEACE_TERMS_BASE_SCORE,
  PEACE_COST_BECOME_VASSAL, PEACE_COST_DEMAND_PROVINCE, PO_BECOME_VASSAL_PRESTIGE / _AE, MAX_PEACE_TREATY_PRESTIGE /
  _AE, DEFENDER_AE_MULT and DIPLOMATIC_INTEREST_DISTANCE come from the overlay; po_become_vassal is read from each war
  goal's peace_options. The subject type made is `vassal` (a vanilla key; a mod without it gets its first subject
  type). Eu4.exe literals: the strength limits 330 / 660 / 3000, the 2-subject limit, the opinion limits -100 / -24,
  the score's 50 and x 2, the log sizes 1 / 2 / 3 by personality key (ai_capitalist, ai_diplomat).
- **Where the AI builds forts** (`preview_ai_fort_choice`). AI_FORT_PER_DEV_RATIO, FORT_CAPITAL_DESIRE,
  FORT_ON_BORDER_MULT and FORT_NEXT_TO_FORT_MULT come from the overlay; the fort building is any `influencing_fort`
  building, its level the building's `fort_level`, terrain `defence` comes from `map/terrain.txt`, and the scripted
  factor is the building's `ai_will_do`. The first two are whole-number defines in eu4.exe (the lua number cast to an
  integer), so Mercator truncates them too: the base game's FORT_CAPITAL_DESIRE 0.5 counts as 0, a mod's 2 counts.
  `mercator_sim_overrides` checks that a modded FORT_CAPITAL_DESIRE makes the AI fortify its capital. Eu4.exe
  literals: 0.9 / 0.8 / 0.5 need factors, / 30, x 3 / x 1.5, / 200, the loan term's 0.5, the 100-day history.
- **`MIN_FAVOURS_FOR_ADDING_TRUST`** (100) is not read. Its use in FUN_1402f8900's callers is not yet traced.
- **Fitted factor.** `manufactory_goods_factor = 2.0` (`eu4_preview_economy.hpp`) was measured on a modded save, not
  taken from eu4.exe.
- **Scripted triggers and effects.** The trigger evaluator decides a subset of EU4's triggers. Leaf conditions it
  cannot decide are counted per key with `MERCATOR_UNDECIDED_DUMP=<file>`; that count is the measure of what scripted
  functionality is still unsupported. Scripted triggers (`common/scripted_triggers`) are read from the files. Effects
  are run only where a system needs them (history effects, events, decisions), and each documents the effects it
  supports.

## Appendix: defines named in code but still literal

Generated by scanning for every upper-case name in `src/extension` that is a numeric define of
the base game's `defines.lua` and is never read as a `"NAMESPACE.NAME"` key anywhere in `src/extension`. 171 mentions,
161 names (2026-12-11).

- `eu4_preview_events.hpp` (52): NAI.ESTATE_MAX_WANTED_INFLUENCE, NAI.ESTATE_MIN_WANTED_CROWNLAND, NAIEconomy.MISSIONARY_FRACTION, NCountry.ESTATE_DROP_LOYALTY_IF_LOST_PRIVILEDGE, NCountry.FEMALE_ADVISOR_CHANCE, NCountry.FIRST_EXTRA_PERSONALITY, NCountry.FORM_MARRIAGE_HIGHER_LEGITIMACY, NCountry.FORM_MARRIAGE_HIGHER_PRESTIGE, NCountry.LAGGINGTECH_CORRUPTION, NCountry.LAGGINGTECH_CORRUPTION_MAX, NCountry.LEGITIMACY_DYNASTY_CHANGE, NCountry.MAX_ARMY_PROFESSIONALISM, NCountry.MAX_EXTRA_PERSONALITIES, NCountry.MAX_WAR_EXHAUSTION, NCountry.MONARCH_DEATH_LEADER_STABILITY_PENALTY, NCountry.MONARCH_DEATH_STABILITY_PENALTY, NCountry.NEW_HEIR_CLAIM_MAX, NCountry.UNREST_DECAY, NCountry.YEARS_PER_EXTRA_PERSONALITY, NDiplomacy.DESIRED_NUM_OF_ELECTORS, NDiplomacy.ESTATE_DISLIKE_ALLIANCE_ON_VC, NDiplomacy.GREAT_POWER_SUBJECT_CONTRIBUTION, NDiplomacy.HRE_FOREIGN_CONTROL_PENALTY, NDiplomacy.HRE_HERETIC_PENALTY, NDiplomacy.HRE_PRINCE_AUTHORITY_THRESHOLD, NDiplomacy.IMPERIAL_AUTHORITY_FROM_PRINCES, NDiplomacy.IMPERIAL_CITY_IA, NDiplomacy.LACK_OF_ELECTORS_HIT, NDiplomacy.LEAVING_GREAT_POWER_YEARS, NDiplomacy.MAX_FREE_CITIES, NDiplomacy.NUM_OF_GREAT_POWERS, NEconomy.AUTONOMY_CHANGE_DURATION, NEconomy.MISSIONARY_MAINTENANCE_AUTONOMY_BASE, NEconomy.MISSIONARY_MAINTENANCE_DEVELOPMENT_FACTOR, NEconomy.TRADE_COMPANY_RELIGION_RESTRICTION, NGovernment.GOVERNMENT_REFORM_YEARLY_BASE_PROGRESS, NMilitary.CONTROL_DEVASTATION_IMPACT, NMilitary.DEVELOPMENT_FOR_BLOCKADE_COST, NMilitary.FORT_PER_DEV_RATIO, NMilitary.LOOTED_MAX, NMilitary.LOOTED_SCALE, NMilitary.LOOT_DEVASTATION_IMPACT, NMilitary.PASSIVE_DEVASTATION_IMPACT, NMilitary.SURRENDER_DEVASTATION_IMPACT, NReligion.AUTHORITY_FROM_AUTONOMY, NReligion.COUNTRY_DEVELOPMENT_DIVIDER, NReligion.KARMA_RESTORE_ON_RULER_DEATH, NReligion.MAX_CARDINALS, NReligion.MAX_CARDINALS_PER_COUNTRY, NReligion.MINIMUM_DEVELOPMENT_ALLOWED, NReligion.MIN_CARDINALS, NReligion.NUMBER_OF_POSSIBLE_CARDINALS
- `eu4_preview_war.hpp` (30): NAI.DEBASE_THRESHOLD, NCountry.PS_DEMAND_NON_WARGOAL_PEACE_PRIMITIVES, NDiplomacy.AE_ATTACKER_DEVELOPMENT, NDiplomacy.AE_DEFENDER_DEVELOPMENT, NDiplomacy.AE_DIFFERENT_RELIGION, NDiplomacy.AE_DISTANCE_BASE, NDiplomacy.AE_HRE_INTERNAL, NDiplomacy.AE_INFIDEL_CONQUEST, NDiplomacy.AE_PRIMITIVES, NDiplomacy.AE_SAME_CULTURE, NDiplomacy.AE_SAME_CULTURE_GROUP, NDiplomacy.AE_SAME_OVERLORD, NDiplomacy.AE_SAME_RELIGION, NDiplomacy.AE_SAME_RELIGION_GROUP, NDiplomacy.ALLY_AE_MULT, NDiplomacy.ALLY_PEACE_COST_MULT, NDiplomacy.AUTONOMY_WARSCORE_COST_MODIFIER, NDiplomacy.GREAT_PROJECT_WARSCORE_COST_MODIFIER, NDiplomacy.PEACE_COST_DEMAND_CAPITAL_MULT, NDiplomacy.PO_DEMAND_PROVINCES_AE, NDiplomacy.PO_RETURN_CORES_AE, NDiplomacy.RIVAL_PEACE_COST_REDUCTION, NDiplomacy.WARGOAL_PEACE_FRACTION, NEconomy.BANKRUPTCY_BUILDING_DESTRUCTION_THRESHOLD, NEconomy.BANKRUPTCY_PROVINCE_DEVASTATION_GAIN, NEconomy.DEBASE_MAX_STORED_MONTHS, NEconomy.DEBASE_MONTHS_PER_CHARGE, NEconomy.INFLATION_FROM_LOAN, NMilitary.DEFAULT_WARGOAL_TICKINGWARSCORE_BONUS, NMilitary.WARGOAL_MAX_BONUS
- `eu4_preview_military_sim.hpp` (21): NAI.COMBAT_PIP_IMPORTANCE, NAI.FIRE_PIP_MULT, NAI.FORT_MOTHBALL_SAFETY_DISTANCE, NAI.MORALE_PIP_MULT, NAI.SHOCK_PIP_MULT, NAIEconomy.ARMY_FRACTION_PEACEFUL, NEconomy.LAND_MAINTENANCE_FACTOR, NEconomy.LAND_TECH_MAINTENANCE_IMPACT, NEconomy.MIN_ARMY_MAINTENANCE, NEconomy.MIN_NAVY_MAINTENANCE, NEconomy.NAVAL_TECH_MAINTENANCE_IMPACT, NGraphics.MAX_LATITUDE_FOR_MAP, NMilitary.ARTILLERY_COST, NMilitary.BLOCKADE_FACTOR, NMilitary.CAPTURED_SHIP_MORALE, NMilitary.CAPTURED_SHIP_STRENGTH, NMilitary.FRONT_LINE_MODIFIER, NMilitary.HEAVY_SHIP_COMBAT_WIDTH, NMilitary.INSUFFICIENT_SUPPORT, NMilitary.NAVAL_BASE_ENGAGEMENT_WIDTH, NMilitary.SUPPLYLIMIT_BASE_MULTIPLIER
- `eu4_preview_trade.hpp` (8): NEconomy.MERCHANT_SPEED, NEconomy.TRADED_FRACTION_FOR_BONUS, NEconomy.TRADE_MERCHANT_PRESENT, NEconomy.TRADE_NON_CAPITAL_OFFICE, NEconomy.TRADE_POWER_HOME_BONUS, NEconomy.TRADE_POWER_HOME_BONUS_MAX, NEconomy.TRADE_PROPAGATE_DIVIDER, NEconomy.TRADE_PROPAGATE_THRESHOLD
- `world_preview_lighting.hpp` (7): NGraphics.EQUATOR_COORDINATE_Y, NGraphics.LIGHT_DIRECTION_X, NGraphics.LIGHT_DIRECTION_Y, NGraphics.LIGHT_DIRECTION_Z, NGraphics.MILD_WINTER_VALUE, NGraphics.NORMAL_WINTER_VALUE, NGraphics.SEVERE_WINTER_VALUE
- `eu4_preview_ai_threat.hpp` (5): NAI.PEACE_BASE_RELUCTANCE, NAI.PEACE_BATTLE_RELUCTANCE, NAI.PEACE_REBELS_FACTOR, NAI.PEACE_WARGOAL_FACTOR, NDiplomacy.MAX_ANNEX_SIZE
- `eu4_preview_rulers.hpp` (5): NCountry.MALE_FERTILITY_GOOD_DIVISOR, NCountry.MAX_HEIR_CLAIM, NCountry.NEW_HEIR_CLAIM_MAX, NCountry.NEW_HEIR_CLAIM_MAX_LEVIATHAN, NCountry.NEW_HEIR_PEAK_LEGITIMACY_CHANCE_AGE
- `world_preview_catalog.hpp` (5): NCountry.MAX_WAR_EXHAUSTION, NCountry.UNREST_DECAY, NEconomy.INFLATION_FROM_LOAN, NMilitary.ARTILLERY_SPEED, NMilitary.CAVALRY_SPEED
- `eu4_preview_military.hpp` (4): NAI.BIGSHIP_FRACTION, NAI.TRANSPORT_FRACTION, NCountry.GALLEY_INLAND_SEA_COAST_RATIO, NCountry.STARTING_ARMY_SIZE_REBEL_THREAT
- `eu4_preview_ai_alliances.hpp` (3): NAI.DIPLOMATIC_ACTION_IMPROVE_RELATIONS_VASSALIZE_FACTOR, NDiplomacy.STABHIT_FOR_BREAKING_ALLIANCE_IN_WAR, NReligion.SAME_MUSLIM_SCHOOL_ALLIANCE_ACCEPTANCE
- `eu4_preview_colonies.hpp` (3): NCountry.COLONIAL_GROWTH_PENALTY, NEconomy.COLONIST_TIME, NEconomy.USE_COLONIZER_RELIGION_ON_COLONY_COMPLETION_WITH_COLONIST
- `eu4_preview_import.hpp` (3): NCountry.ESTATE_INFLUENCE_PER_DEV, NCountry.ESTATE_MIN_DISTRIBUTED_CROWNLAND, NCountry.ESTATE_START_CROWNLAND_INFLUENCE
- `eu4_preview_technology.hpp` (3): NCountry.TECH_AHEAD_OF_TIME, NCountry.TECH_TIME_COST, NDiplomacy.SPY_NETWORK_TECH_EFFECT_MAX
- `world_preview_camera.hpp` (3): NFrontend.CAMERA_MAX_HEIGHT, NFrontend.CAMERA_MIN_DIST_FOR_ROTATE, NFrontend.CAMERA_MIN_HEIGHT
- `world_preview_lighting_tests.hpp` (3): NGraphics.LIGHT_DIRECTION_X, NGraphics.LIGHT_DIRECTION_Y, NGraphics.LIGHT_DIRECTION_Z
- `world_preview_win.cpp` (3): NCountry.MONARCH_DEATH_STABILITY_PENALTY, NEconomy.AUTONOMY_CHANGE_DURATION, NGraphics.PROVINCE_NAME_DRAW_DISTANCE
- `eu4_preview_advisors.hpp` (2): NAI.ADVISOR_MIN_SKILL_RELUCTANT_FIRE, NAI.ADVISOR_PROMOTION_AGE_CUTOFF
- `eu4_preview_ai_spending.hpp` (2): NAI.AI_USES_HISTORICAL_IDEA_GROUPS, NCountry.TECH_AHEAD_OF_TIME
- `eu4_preview_cores.hpp` (2): NCountry.CORE_COLONY, NCountry.CORE_SAME_REGION
- `eu4_preview_ai_claims.hpp` (1): NAI.VASSAL_FABRICATE_CLAIMS
- `eu4_preview_ai_coalitions.hpp` (1): NDiplomacy.COALITION_YEARS
- `eu4_preview_ai_favors.hpp` (1): NDiplomacy.MIN_FAVOURS_FOR_ADDING_TRUST
- `eu4_preview_economy.hpp` (1): NCountry.OVEREXTENSION_OVERSEAS_FACTOR
- `eu4_preview_ideas.hpp` (1): NCountry.MAX_IDEA_GROUPS_FROM_SAME_CATEGORY
- `world_preview_labels_win.hpp` (1): NGraphics.MIN_PROVINCES_FOR_NAME_ON_MAP
- `world_preview_ui_win.hpp` (1): NMilitary.ART_SUPPRESSION
