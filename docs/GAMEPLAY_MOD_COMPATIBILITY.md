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

## Remaining base-game assumptions

- **325 defines are still literals.** The code names each one in a comment but uses the base-game value. Most
  are in systems written before this change: events, the military simulation, war, rulers and trade. The full list is
  below. New code reads `catalog.defines`, and older systems move over as they are worked on.
- **Engine-reserved tags.** `REB`, `PIR` and `NAT` (rebels, pirates, natives) are fixed by eu4.exe itself, so they are
  engine semantics.
- **Estate names.** Each estate privilege is matched to its estate by a prefix taken from a fixed list of base-game
  estates (`eu4_preview_import.hpp`). It should come from the `privileges` lists in `common/estates`. A mod estate whose
  name is not in that list gets no privileges.
- **Lucky-nation triggers.** Only `always`, `exists`, `is_year`, `NOT`, `AND` and `OR` are read. Any other trigger
  counts as false and is reported on stderr. EU4 checks the list again later in the game (for example, Spain takes
  over from Castile); Mercator chooses once. The random-lucky rule (`RANDOM_LUCKY_*`) is not modelled.
- **Fort models.** The map's fort table (`catalog.fort_levels`, also the siege garrison's level) takes 1 - 4 from the
  digits of `fort_15th` - `fort_18th` (`eu4_preview_buildings.hpp`). Ranking fort buildings by `fort_level` instead
  would count the native palisade (`fort_level = 1`) and shift every vanilla garrison, so it waits for the siege rules'
  own reading of fort_level. The AI's building spender now leaves out the buildings marked `influencing_fort = yes`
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
- **`MIN_FAVOURS_FOR_ADDING_TRUST`** (100) is not read. Its use in FUN_1402f8900's callers is not yet traced.
- **Fitted factor.** `manufactory_goods_factor = 2.0` (`eu4_preview_economy.hpp`) was measured on a modded save, not
  taken from eu4.exe.
- **Scripted triggers and effects.** The trigger evaluator decides a subset of EU4's triggers. Leaf conditions it
  cannot decide are counted per key with `MERCATOR_UNDECIDED_DUMP=<file>`; that count is the measure of what scripted
  functionality is still unsupported. Scripted triggers (`common/scripted_triggers`) are read from the files. Effects
  are run only where a system needs them (history effects, events, decisions), and each documents the effects it
  supports.

## Appendix: defines named in code but still literal

Generated by scanning `src/extension` for define names that are not read through `catalog.defines`.

- `eu4_preview_events.hpp` (102): NAI.CORRUPTION_BUDGET_FRACTION, NAI.ESTATE_INTERACTION_THRESHOLD, NAI.ESTATE_MAX_PRIVILEGES, NAI.ESTATE_MAX_WANTED_INFLUENCE, NAI.ESTATE_MIN_WANTED_CROWNLAND, NAI.ESTATE_PRIVILEGE_GRANT_THRESHOLD, NAI.ESTATE_PRIVILEGE_LAST_PENALTY, NAI.ESTATE_PRIVILEGE_REVOKE_THRESHOLD, NAIEconomy.MISSIONARY_FRACTION, NCountry.ADVISOR_COST_INCREASE_PER_YEAR, NCountry.AGE_OF_ADULTHOOD, NCountry.BASE_HEIR_BIRTH, NCountry.CORRUPTION_COST, NCountry.CULTURAL_UNION_MIN_DEV, NCountry.CULTURAL_UNION_MIN_RANK, NCountry.ESTATE_DEFAULT_LOYALTY, NCountry.ESTATE_DROP_LOYALTY_IF_LOST_PRIVILEDGE, NCountry.ESTATE_LOYALTY_DECAY_BASE_MIN, NCountry.FACTION_BOOST_SIZE, NCountry.FEMALE_ADVISOR_CHANCE, NCountry.FIRST_EXTRA_PERSONALITY, NCountry.FORM_MARRIAGE_HIGHER_LEGITIMACY, NCountry.FORM_MARRIAGE_HIGHER_PRESTIGE, NCountry.HEIR_DEATH, NCountry.HORDE_UNITY_PER_LOOT, NCountry.LAGGINGTECH_CORRUPTION, NCountry.LAGGINGTECH_CORRUPTION_MAX, NCountry.LEGITIMACY_DYNASTY_CHANGE, NCountry.MAX_ARMY_PROFESSIONALISM, NCountry.MAX_EXTRA_PERSONALITIES, NCountry.MAX_QUEEN_AGE, NCountry.MAX_WAR_EXHAUSTION, NCountry.MONARCH_DEATH, NCountry.MONARCH_DEATH_LEADER_STABILITY_PENALTY, NCountry.MONARCH_DEATH_MIN_CHANCE_MODIFIER, NCountry.MONARCH_DEATH_STABILITY_PENALTY, NCountry.MONARCH_MAX_SKILL, NCountry.MONARCH_MIN_SKILL, NCountry.NEW_HEIR_CLAIM_MAX, NCountry.PS_FACTION_BOOST, NCountry.UNREST_DECAY, NCountry.YEARS_OF_NATIONALISM, NCountry.YEARS_PER_EXTRA_PERSONALITY, NDiplomacy.DESIRED_NUM_OF_ELECTORS, NDiplomacy.ESTATE_DISLIKE_ALLIANCE_ON_VC, NDiplomacy.GREAT_POWER_SUBJECT_CONTRIBUTION, NDiplomacy.HRE_FOREIGN_CONTROL_PENALTY, NDiplomacy.HRE_HERETIC_PENALTY, NDiplomacy.HRE_PRINCE_AUTHORITY_THRESHOLD, NDiplomacy.IMPERIAL_AUTHORITY_FROM_PRINCES, NDiplomacy.IMPERIAL_CITY_IA, NDiplomacy.LACK_OF_ELECTORS_HIT, NDiplomacy.LEAVING_GREAT_POWER_YEARS, NDiplomacy.MAX_FREE_CITIES, NDiplomacy.MAX_WARSCORE, NDiplomacy.NUM_OF_GREAT_POWERS, NDiplomacy.REVANCHISM_MONTHLY_DECAY, NDiplomacy.TRUCE_YEARS, NEconomy.AUTONOMY_CHANGE_DURATION, NEconomy.BANKRUPTCY_DURATION, NEconomy.CAPITAL_MAX_AUTONOMY, NEconomy.DEBASE_ADDED_CORRUPTION, NEconomy.DECREASE_AUTONOMY_MIN, NEconomy.DECREASE_AUTONOMY_STEP, NEconomy.INCREASE_AUTONOMY_MAX, NEconomy.INCREASE_AUTONOMY_STEP, NEconomy.MISSIONARY_MAINTENANCE_AUTONOMY_BASE, NEconomy.MISSIONARY_MAINTENANCE_DEVELOPMENT_FACTOR, NEconomy.TRADE_COMPANY_RELIGION_RESTRICTION, NGame.AGE_USHER_IN_TIME, NGovernment.GOVERNMENT_REFORM_BASE_COST, NGovernment.GOVERNMENT_REFORM_COST_INCREASE, NGovernment.GOVERNMENT_REFORM_YEARLY_BASE_PROGRESS, NMilitary.ADMIRAL_BLOCKADE_BONUS_PER_SIEGE_PIP, NMilitary.ART_LOOT, NMilitary.CAV_LOOT, NMilitary.CONTROL_DEVASTATION_IMPACT, NMilitary.DEVELOPMENT_FOR_BLOCKADE_COST, NMilitary.FORT_DEVASTATION_IMPACT, NMilitary.FORT_PER_DEV_RATIO, NMilitary.INF_LOOT, NMilitary.LOOTED_DAYS, NMilitary.LOOTED_MAX, NMilitary.LOOTED_RECOVERY, NMilitary.LOOTED_SCALE, NMilitary.LOOT_DEVASTATION_IMPACT, NMilitary.NOMAD_LOOT_TRADITION, NMilitary.PASSIVE_DEVASTATION_IMPACT, NMilitary.REVANCHISM_DEVASTATION_IMPACT, NMilitary.SURRENDER_DEVASTATION_IMPACT, NReligion.AUTHORITY_FROM_AUTONOMY, NReligion.COUNTRY_DEVELOPMENT_DIVIDER, NReligion.KARMA_RESTORE_ON_RULER_DEATH, NReligion.MAX_CARDINALS, NReligion.MAX_CARDINALS_PER_COUNTRY, NReligion.MAX_PAPAL_INFLUENCE, NReligion.MINIMUM_DEVELOPMENT_ALLOWED, NReligion.MIN_CARDINALS, NReligion.NUMBER_OF_POSSIBLE_CARDINALS, NReligion.REFORM_DESIRE_PER_YEAR, NReligion.YEARLY_PAPAL_INFLUENCE_CATHOLIC, NReligion.YEARLY_PAPAL_INFLUENCE_PER_CARDINAL
- `eu4_preview_military_sim.hpp` (63): NAI.ADVISOR_BUDGET_FRACTION_MIN, NAI.ARMY_BUDGET_FRACTION, NAI.COMBAT_PIP_IMPORTANCE, NAI.FIRE_PIP_MULT, NAI.FORT_BUDGET_FRACTION, NAI.FORT_MOTHBALL_SAFETY_DISTANCE, NAI.INCOME_SAVINGS_FRACTION, NAI.MAX_SAVINGS, NAI.MORALE_PIP_MULT, NAI.SHOCK_PIP_MULT, NAIEconomy.ARMY_FRACTION_MILITARIST, NAIEconomy.ARMY_FRACTION_MILITARIZE, NAIEconomy.ARMY_FRACTION_PEACEFUL, NAIEconomy.BUDGETING_ADJUSTMENT_STEP, NAIEconomy.FORT_FRACTION_MILITARIST, NAIEconomy.FORT_FRACTION_MILITARIZE, NCountry.STATE_MAINTENANCE_CONTINENT_FACTOR, NCountry.STATE_MAINTENANCE_CULTURE_FACTOR, NCountry.STATE_MAINTENANCE_DEV_FACTOR, NCountry.STATE_MAINTENANCE_DISTANCE_FACTOR, NEconomy.LAND_MAINTENANCE_FACTOR, NEconomy.LAND_TECH_MAINTENANCE_IMPACT, NEconomy.MIN_ARMY_MAINTENANCE, NEconomy.MIN_NAVY_MAINTENANCE, NEconomy.NAVAL_TECH_MAINTENANCE_IMPACT, NGraphics.MAX_LATITUDE_FOR_MAP, NMilitary.ARTILLERY_COST, NMilitary.ARTILLERY_SPEED, NMilitary.ARTILLERY_TIME, NMilitary.ART_REGIMENT_MANPOWER_COST, NMilitary.ASSAULT_ATTACKER_LOSS, NMilitary.ASSAULT_DEFENDER_LOSS, NMilitary.ASSAULT_DICE_MODIFIER, NMilitary.ASSAULT_WIDTH_LIMIT, NMilitary.BATTLE_DAILY_MORALE_DAMAGE, NMilitary.BLOCKADE_FACTOR, NMilitary.CAPTURED_SHIP_MORALE, NMilitary.CAPTURED_SHIP_STRENGTH, NMilitary.CAVALRY_SPEED, NMilitary.COMBAT_DICE_SIDE, NMilitary.DAYS_PER_PHASE, NMilitary.DAYS_PER_SIEGE_PHASE, NMilitary.FRONT_LINE_MODIFIER, NMilitary.HEAVY_SHIP_COMBAT_WIDTH, NMilitary.HEAVY_SHIP_SAILORS_COST, NMilitary.INFANTRY_SPEED, NMilitary.INSUFFICIENT_SUPPORT, NMilitary.LOW_MORALE_THRESHOLD, NMilitary.MAX_BREACH, NMilitary.MONTHLY_REINFORCE, NMilitary.MORALE_RECOVERY_SPEED, NMilitary.MORALE_RECOVERY_SPEED_OWN_TERRITORY, NMilitary.NAVAL_BASE_ENGAGEMENT_WIDTH, NMilitary.RESERVE_DAILY_MORALE_DAMAGE, NMilitary.SIEGE_ATTRITION, NMilitary.SIEGE_DISEASE_IMPACT, NMilitary.SIEGE_FORCE_NEEDED_MULTIPLIER, NMilitary.SIEGE_GARRISON_SURRENDER, NMilitary.SIEGE_WIN, NMilitary.SUPPLYLIMIT_BASE_MULTIPLIER, NMilitary.TRANSPORT_SHIP_SAILORS_COST, NMilitary.WARSCORE_MAX_FROM_BATTLES, NMilitary.WAR_LENGTH_DAMAGE_MODIFIER
- `eu4_preview_war.hpp` (50): NAI.ACCEPTABLE_FRACTION_OF_INTEREST_PAYMENTS, NAI.DEBASE_THRESHOLD, NCountry.OVEREXTENSION_FACTOR, NCountry.PS_DEMAND_NON_WARGOAL_PEACE, NCountry.PS_DEMAND_NON_WARGOAL_PEACE_PRIMITIVES, NDiplomacy.AE_ATTACKER_DEVELOPMENT, NDiplomacy.AE_DEFENDER_DEVELOPMENT, NDiplomacy.AE_DIFFERENT_RELIGION, NDiplomacy.AE_DISTANCE_BASE, NDiplomacy.AE_HRE_INTERNAL, NDiplomacy.AE_INFIDEL_CONQUEST, NDiplomacy.AE_PRIMITIVES, NDiplomacy.AE_PROVINCE_CAP, NDiplomacy.AE_SAME_CULTURE, NDiplomacy.AE_SAME_CULTURE_GROUP, NDiplomacy.AE_SAME_OVERLORD, NDiplomacy.AE_SAME_RELIGION, NDiplomacy.AE_SAME_RELIGION_GROUP, NDiplomacy.ALLY_AE_MULT, NDiplomacy.ALLY_PEACE_COST_MULT, NDiplomacy.AUTONOMY_WARSCORE_COST_MODIFIER, NDiplomacy.DEFENDER_AE_MULT, NDiplomacy.GREAT_PROJECT_WARSCORE_COST_MODIFIER, NDiplomacy.MAX_PEACE_TREATY_AE, NDiplomacy.MAX_PEACE_TREATY_COST, NDiplomacy.MAX_PEACE_TREATY_PRESTIGE, NDiplomacy.PEACE_COST_DEMAND_CAPITAL_MULT, NDiplomacy.PEACE_COST_DEMAND_PROVINCE, NDiplomacy.PEACE_COST_GOLD_MAX, NDiplomacy.PEACE_COST_GOLD_STEP, NDiplomacy.PO_DEMAND_PROVINCES_AE, NDiplomacy.PO_DEMAND_PROVINCES_PRESTIGE, NDiplomacy.PO_RETURN_CORES_AE, NDiplomacy.RIVAL_PEACE_COST_REDUCTION, NDiplomacy.SCALED_TRUCE_YEARS, NDiplomacy.TRUCE_YEARS, NDiplomacy.WARGOAL_PEACE_FRACTION, NEconomy.BANKRUPTCY_BUILDING_DESTRUCTION_THRESHOLD, NEconomy.BANKRUPTCY_DURATION, NEconomy.BANKRUPTCY_PROVINCE_DEVASTATION_GAIN, NEconomy.BANK_LOAN_DURATION, NEconomy.BASE_INTERESTS, NEconomy.DEBASE_ADDED_CORRUPTION, NEconomy.DEBASE_MAX_STORED_MONTHS, NEconomy.DEBASE_MONTHS_PER_CHARGE, NEconomy.INFLATION_FROM_LOAN, NEconomy.MINIMUM_INTERESTS, NMilitary.DEFAULT_WARGOAL_TICKINGWARSCORE_BONUS, NMilitary.SUPERIORITY_WARGOAL_WARSCORE_THRESHOLD, NMilitary.WARGOAL_MAX_BONUS
- `eu4_preview_advisors.hpp` (13): NAI.ADVISOR_BUDGET_FRACTION_MIN, NAI.ADVISOR_BUDGET_THRESHOLD, NAI.ADVISOR_MIN_SKILL_RELUCTANT_FIRE, NAI.ADVISOR_PROMOTION_AGE_CUTOFF, NAI.ARMY_BUDGET_FRACTION, NAIEconomy.BUDGETING_ADJUSTMENT_STEP, NCountry.ADVISOR_COST_INCREASE_PER_YEAR, NCountry.MAXIMUM_ADVISOR_SKILL, NCountry.MINIMUM_ADVISOR_DURATION, NCountry.MINIMUM_ADVISOR_DURATION_CHANCE_VALUE, NCountry.PROMOTE_COST_MONTHS_ADVISOR_SALARY, NCountry.SCRIPTED_ADVISOR_DISCOUNT, NEconomy.ADVISOR_COST
- `eu4_preview_ai_threat.hpp` (13): NAI.PEACE_ACCEPTANCE_NON_BELLIGERENT, NAI.PEACE_BASE_RELUCTANCE, NAI.PEACE_BATTLE_RELUCTANCE, NAI.PEACE_CAPITAL_FACTOR, NAI.PEACE_FORCE_BALANCE_FACTOR, NAI.PEACE_MILITARY_STRENGTH_FACTOR, NAI.PEACE_OTHER_WAR_FORCE_BALANCE_MULT, NAI.PEACE_REBELS_FACTOR, NAI.PEACE_TIME_MAX_MONTHS, NAI.PEACE_TIME_MONTHS, NAI.PEACE_WARGOAL_FACTOR, NDiplomacy.MAX_ANNEX_SIZE, NDiplomacy.MAX_WARSCORE
- `eu4_preview_rulers.hpp` (13): NCountry.AGE_OF_ADULTHOOD, NCountry.BASE_HEIR_BIRTH, NCountry.CONSORT_TAKEOVER_LEGITIMACY_HIT, NCountry.DICTATORSHIP_TRADITION_FOR_REPUBLIC, NCountry.HEIR_DEATH, NCountry.MALE_FERTILITY_GOOD_DIVISOR, NCountry.MAX_HEIR_CLAIM, NCountry.MONARCH_DEATH, NCountry.MONARCH_DEATH_MIN_CHANCE_MODIFIER, NCountry.NEW_HEIR_CHANCE_THRESHOLD, NCountry.NEW_HEIR_CLAIM_MAX, NCountry.NEW_HEIR_CLAIM_MAX_LEVIATHAN, NCountry.NEW_HEIR_PEAK_LEGITIMACY_CHANCE_AGE
- `eu4_preview_economy.hpp` (12): NCountry.ESTATE_ANGRY_THRESHOLD, NCountry.ESTATE_HAPPY_THRESHOLD, NCountry.ESTATE_INFLUENCE_LEVEL_1, NCountry.OVEREXTENSION_FACTOR, NCountry.OVEREXTENSION_OVERSEAS_FACTOR, NCountry.TRIBE_STARTING_DEV, NEconomy.CAPITAL_MAX_AUTONOMY, NEconomy.GOLD_MINE_SIZE, NMilitary.MAX_MANPOWER, NMilitary.MAX_SAILORS, NMilitary.MIN_MONTHLY_MANPOWER, NMilitary.MIN_MONTHLY_SAILORS
- `eu4_preview_trade.hpp` (11): NEconomy.MERCHANT_MAX_POWER_BONUS, NEconomy.MERCHANT_SPEED, NEconomy.TRADED_FRACTION_FOR_BONUS, NEconomy.TRADE_ADDED_VALUE_MODIFER, NEconomy.TRADE_CAPITAL_POWER, NEconomy.TRADE_MERCHANT_PRESENT, NEconomy.TRADE_NON_CAPITAL_OFFICE, NEconomy.TRADE_POWER_HOME_BONUS, NEconomy.TRADE_POWER_HOME_BONUS_MAX, NEconomy.TRADE_PROPAGATE_DIVIDER, NEconomy.TRADE_PROPAGATE_THRESHOLD
- `world_preview_catalog.hpp` (11): NAI.PS_SHORT_TERM_POOL, NCountry.BASE_POWER_INCREASE, NCountry.ESTATE_DEFAULT_LOYALTY, NCountry.MAX_WAR_EXHAUSTION, NCountry.POWER_MAX, NCountry.PS_BOOST_STABILITY, NCountry.TRIBE_STARTING_DEV, NCountry.UNREST_DECAY, NEconomy.GOLD_MINE_SIZE, NEconomy.INFLATION_FROM_LOAN, NMilitary.WARSCORE_MAX_FROM_BATTLES
- `eu4_preview_ai_spending.hpp` (10): NAI.AI_USES_HISTORICAL_IDEA_GROUPS, NAI.DEVELOPMENT_CAP_BASE, NAI.DEVELOPMENT_CAP_MULT, NCountry.POWER_MAX, NCountry.PS_BOOST_STABILITY, NCountry.PS_BUY_IDEA, NCountry.PS_IMPROVE_PROVINCE_BASE, NCountry.PS_REDUCE_INFLATION, NCountry.TECH_AHEAD_OF_TIME, NEconomy.INFLATION_ACTION_REDUCTION
- `eu4_preview_colonies.hpp` (10): NAI.COLONY_BUDGET_FRACTION, NCountry.COLONIAL_GROWTH_PENALTY, NCountry.INITIAL_REGULAR_COLONY, NCountry.MAX_CROWN_COLONIES, NCountry.PROVINCE_DISCOVERY_YEARS_RELIGION, NCountry.PROVINCE_DISCOVERY_YEARS_TECHNOLOGY, NCountry.REGULAR_COLONY_GROWTH, NEconomy.COLONIAL_MAINTENANCE_FACTOR, NEconomy.COLONIST_TIME, NEconomy.USE_COLONIZER_RELIGION_ON_COLONY_COMPLETION_WITH_COLONIST
- `eu4_preview_cores.hpp` (9): NCountry.CORE_COLONY, NCountry.CORE_HAD_CLAIM, NCountry.CORE_OVERSEAS, NCountry.CORE_SAME_REGION, NCountry.MONTHS_TO_CORE, NCountry.MONTHS_TO_CORE_MAXIMUM, NCountry.MONTHS_TO_CORE_MINIMUM, NCountry.PS_MAKE_PROVINCE_CORE, NDiplomacy.AE_PROVINCE_CAP
- `eu4_preview_military.hpp` (7): NAI.BIGSHIP_FRACTION, NAI.TRANSPORT_FRACTION, NCountry.GALLEY_INLAND_SEA_COAST_RATIO, NCountry.STARTING_ARMY_SIZE, NCountry.STARTING_ARMY_SIZE_AT_WAR, NCountry.STARTING_ARMY_SIZE_REBEL_THREAT, NCountry.STARTING_FLEET_SIZE
- `world_preview_win.cpp` (6): NCountry.IDEA_TO_TECH, NCountry.MONARCH_DEATH_STABILITY_PENALTY, NDiplomacy.DAYS_TO_DECLARE_WAR, NEconomy.AUTONOMY_CHANGE_DURATION, NEconomy.CAPITAL_MAX_AUTONOMY, NGraphics.PROVINCE_NAME_DRAW_DISTANCE
- `eu4_preview_ai_buildings.hpp` (4): NEconomy.BASE_INTERESTS, NEconomy.MINIMUM_INTERESTS, NMilitary.MAX_MANPOWER, NMilitary.MAX_SAILORS
- `eu4_preview_ai_claims.hpp` (4): NAI.DIPLOMATIC_ACTION_PERSONALITY_MULT, NAI.PEACE_TERMS_PROVINCE_STRATEGY_THRESHOLD, NAI.VASSAL_FABRICATE_CLAIMS, NDiplomacy.DIPLOMAT_COOLDOWN_TIME
- `eu4_preview_ideas.hpp` (4): NCountry.ABANDON_IDEAGROUP_REFUND, NCountry.IDEA_TO_TECH, NCountry.MAX_IDEA_GROUPS_FROM_SAME_CATEGORY, NCountry.PS_BUY_IDEA
- `eu4_preview_import.hpp` (4): NCountry.ESTATE_DEFAULT_LOYALTY, NCountry.ESTATE_INFLUENCE_PER_DEV, NCountry.ESTATE_MIN_DISTRIBUTED_CROWNLAND, NCountry.ESTATE_START_CROWNLAND_INFLUENCE
- `eu4_preview_technology.hpp` (4): NCountry.PS_ADVANCE_TECH, NCountry.TECH_AHEAD_OF_TIME, NCountry.TECH_TIME_COST, NDiplomacy.SPY_NETWORK_TECH_EFFECT_MAX
- `eu4_preview_development.hpp` (2): NCountry.PS_IMPROVE_PROVINCE_BASE, NCountry.PS_IMPROVE_PROVINCE_CAPITAL_DISCOUNT
- `eu4_preview_institutions.hpp` (2): NCountry.ADVISOR_COST_INCREASE_PER_YEAR, NCountry.EMBRACE_INSTITUTION_COST
- `eu4_preview_ai_favors.hpp` (1): NDiplomacy.MIN_FAVOURS_FOR_ADDING_TRUST
