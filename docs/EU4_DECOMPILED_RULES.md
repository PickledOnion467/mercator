# EU4 rules recovered from eu4.exe

Behaviour read from the decompiled EU4 executable (Ghidra 12.2, project in `C:\Users\user\Tools\ghidra_projects\EU4`), written as rules rather than code. EU4 ships without debug symbols, so functions are named by address. All values in the game code are fixed point: 1000 means 1.0.

## Method

Each define in `common/defines.lua` is read by name in one loader function (`FUN_14048c940`). Just before each name, the loader passes the address of the variable it fills, so the name leads to the variable, and the variable leads to the code that reads it. The scripts are in `C:\Users\user\Tools\ghidra_scripts`:

- **`TraceDefines.java`:** a define name → its variable → the decompiled functions that read it.
- **`DefineTable.java`:** the full table of the 2,415 defines and their variables, saved in `C:\Users\user\Tools\ghidra_work\defines.txt`.
- **`Callers.java`, `DumpAround.java`, `StringRefs.java`, `BytesRefs.java`, `PointerSearch.java`, `ReadValues.java`:** lookups used along the way.

The source paths the game logs give the files: `C:\mnt\gsg\eu4\eu4\eu4\source\combat.cpp` and `subunit.cpp`.

## Land battle damage (combat.cpp)

`FUN_140226fb0` runs a battle day and calls `FUN_140225860` once for each regiment in the front line, and again for artillery in the back row.

**Roll.** x = the side's die + the regiment's offensive pip for the phase (fire or shock) − the target's defensive pip + a side modifier + 2, clamped to 0–21. Artillery behind the target lowers the target's defensive pip by half of its own. The base is 25 + 25 × x (logged as "Combat Str Dice Roll"). That is 5 × (15 + 5 × roll), the same shape as the community formula, but clamped.

**Men lost by the target.** 0.2 × base × the attacker's line modifier (`FRONT_LINE_MODIFIER` 1.0, or `BACK_LINE_MODIFIER` 0.5 for back-row artillery). Then multiplied by:
- the attacker's discipline (a base, plus mercenary discipline for mercenaries, plus the discipline modifier);
- the attacking regiment's men;
- its unit type's fire or shock value (technology plus modifiers);
- combat ability;
- (1 + fire or shock damage dealt) × (1 + damage received, at least −0.95);
- 2 when the target is artillery.

It is divided by the target's military tactics.

**Morale lost by the target.** A second roll adds the offensive minus defensive morale pips ("Combat Mor Roll"). Its base is multiplied by:
- the line modifier, discipline and men, as above;
- the attacker's maximum morale / 2.7 (a constant in the code);
- the fire or shock value and combat ability;
- (1 + morale damage dealt) × (1 + morale damage received).

It is divided by tactics.

**Both kinds** are multiplied by 1 + `WAR_LENGTH_DAMAGE_MODIFIER` × battle days. Regiments in the back row take × `BACK_LINE_STRENGTH_DAMAGE_TAKEN_MODIFIER` (0) and × `BACK_LINE_MORALE_DAMAGE_TAKEN_MODIFIER` (0.4). Damage is applied by `TakeDamage` (subunit.cpp).

**Every day:**
- Regiments in the line lose `BATTLE_DAILY_MORALE_DAMAGE` × the side's maximum morale. Reserves lose `RESERVE_DAILY_MORALE_DAMAGE` × (1 − reserves organisation).
- A regiment with under 1 man or under 0.01 morale leaves the battle.

**Mercator:** `preview_regiment_hit` and `preview_advance_battles` in `src/extension/eu4_preview_military_sim.hpp` follow these rules. Two parts are not applied yet:
- the strength-quarter factor on the flank branch;
- the per-regiment side modifier, whose source is not yet identified.

At the start date, the damage and combat ability modifiers are 0. The study battle at Bordeaux (13 against 14 regiments) now lasts 12 days: France won with 30% losses, and England lost 51%.

This replaces two earlier approximations: damage scaled by morale share, and a 1.5 tuning multiplier. Neither exists in EU4.

## Supply limit

`FUN_1409fbce0` computes a province's supply limit for a country: (`SUPPLYLIMIT_BASE_MULTIPLIER` 6 + the flat `supply_limit` modifier + the terrain's `supply_limit`, labelled "TERRAIN_COLON") × (1 + a modifier sum from `FUN_1409fad90`).

The modifier sum's parts, with the labels the game uses for them:
- **`SUPPLY_OWNER`:** +0.25 when the country owns and controls the province.
- **`SUPPLY_CORE`:** +0.1 on its cores.
- **`SUPPLY_ACCESS`:** +0.1 with military access.
- **`SUPPLY_ALLIED`** and **`SUPPLY_CONTROLLER`:** a float constant, for allied land and for land it occupies.
- **`FROM_TECHNOLOGY`:** a technology term. mil.txt has `supply_limit = 0.5` at several levels.
- **Province modifiers:** the province's own `supply_limit_modifier` (development 0.02 a point, coastal, climate, winter).
- **Country modifier:** the controller's global supply limit modifier.

The owner bonus and the rest are exclusive in the code. Where the country owns and controls the province, it gets +0.25 and nothing more. Otherwise the first of access, core, allied or occupied gives +0.1 (a float constant, 0.1). The game shows the integer part.

With the province modifiers (development, coastal, climate, winter) and no technology term (military technology's `supply_limit` starts at level 5; France is at 3), this matches all seven live tooltips from February 1445 exactly:

| Province | Mercator | EU4 |
|---|---|---|
| Paris | 25 | 25 |
| Reims | 23 | 23 |
| Chartres | 23 | 23 |
| Troyes | 22 | 22 |
| Nemours | 20 | 20 |
| Blois | 15 | 15 |
| Caux | 27 | 27 |

Two notes on that match:
- **Caux:** a French core held by England, so France gets the +0.1 core bonus there.
- **Blois:** Mercator doesn't model military access, so Blois gets no bonus and shows 15. With France's access there it would be 17, unless that winter was normal there. EU4 rolls winter severity each year, and a normal winter gives 15.

Mercator applies the climate file's winter zone throughout winter.

## Attrition

**Weight against supply (`FUN_1401a4d70`, tooltip "ATTRITION_FROM_SUPPLY_LIMIT" with WEIGHT and SUPPLY):** when the country's weight in the province (its regiments) exceeds the supply limit, this part is weight / supply in percent; otherwise 0. For example, 30 regiments on a limit of 20 lose 1.5% a month.

**Province attrition (`FUN_1409fc360`):**
- The province's own attrition modifier (unless exempt).
- Hostile attrition, when the province is held by a foreign, non-allied country that also owns it: the owner's `hostile_attrition`, plus the province's `local_hostile_attrition`, plus `SIEGE_ATTRITION` (1) while the province is besieged.
- The static modifiers give `local_hostile_attrition`: tropical 2, arctic and arid 1, mild/normal/severe winter 1/2/3, mild/normal/severe monsoon 0.5/1/1.5.

**Total (`FUN_1401a5080`):** max(supply + province, hostile part (`FUN_1409fc8d0`)) × (1 + land attrition, at least 0.1), capped at the province's maximum attrition (`max_attrition`, 5). Ships at sea or on the coast use `ARMY_ATTRITION_AT_SEA` (10) or `ARMY_ATTRITION_AT_COAST` (1) instead.

**Mercator:** `preview_advance_military_month` applies this monthly. It treats "foreign, non-allied" as "at war with the owner", since there are no alliances yet. Winter uses the northern December–February window. Monsoons are left out because their season is not in the files. My earlier guessed slope, 10% × (weight / limit − 1), is replaced.

## Starting treasury

At game start (`FUN_1402e64f0`), the game sets each country's treasury to 0 (`SetTreasury`, country.cpp, which stores it at offset 0xbb0). It then adds max(2 × X, 50 ducats) (`ChangeTreasury`). X (`FUN_140339690`) is the country's modifier slot 0x18 plus a per-province tax value summed over the provinces it owns and controls. Newly released countries (dynamiccountries.cpp) get exactly 50.

Taking X as Mercator's monthly tax, the rule matches the 1444 save two days in: median error 3.3%, with 449 of 665 countries within 5%. The earlier fit had a median of 7.7%, with 73 within 5%. Most countries sit at the 50 minimum; France has 50.26. Misses come from early spending (Ottomans 40, Castile 36, both at war) and from Ming, the only country above the minimum: 74 here against 106. That suggests X is a little more than monthly tax. Mercator uses max(2 × monthly tax, 50).

### The ledger, and a month booked at the start

A save's country `ledger` holds the income and expense tables: `lastmonthincometable`, `lastyearincome`, `lastyearexpense` and `totalexpensetable`. Two switches in eu4.exe give the slot names.

- **Income slots** (`FUN_140af28a0`): 0 tax, 1 production, 2 trade, 3 gold, 4 tariffs, 5 vassals, 6 harbor fees, 7 subsidies, 8 war reparations, 9 loans, 10 gifts, 11 events, 12 spoils of war, 13 treasure fleet, 14 siphoned income, 15 condottieri, 16 knowledge sharing, 17 blockades, 18 looting.
- **Expense slots** (`FUN_140af29f0`): 0 advisor salaries, 1 interest, 2 state maintenance, 3 harbor fees, 4 subsidies, 5 war reparations, 6 army, 7 fleet, 8 forts, 9 colonial maintenance, 10 missionaries, 11 raising armies, 12 building fleets, 13 building forts, 14 buildings, 15 supporting rebels, 16 repaid loans, 17 gifts, 18 hiring advisors (`EXPENSECOURT`), 19 events, 20 peace, 21 vassal fee, 22 tariffs, 23 supporting loyalists, 24 sending officers, 25 siphoned income, 26 condottieri, 27 rooting out corruption, 28 embracing institutions, 29 great power actions, 30 knowledge sharing, 31 trade company investments, 33 blockades, 34 looting, 35 great projects, 36 centre of trade upgrades, 37 colony changes.

Debasing books under income slot 9. Venice's 89 in the 1445 save is 6 × its estimated loan of 14.875, so it is one charge.

**Mercator:** each country keeps the same tables (`military_values::income_book` / `expense_book`), booked where the treasury changes. The economy dump writes them as `ledger TAG <income> | <expenses>` lines. The scratchpad script `cmpledger.py` compares them with the 1445 save's `lastyearincome` / `lastyearexpense`.

**Hiring an advisor costs its price.** The price (`FUN_1401ac4c0`) is salary × max(1, (80 − years since the advisor's date) / 5). It is paid from the treasury under expense slot 18. The 69 countries with advisors in the 1445 save are the 69 with that slot (Ottomans 54.6, Austria 64.0, England 72.7). Mercator had treated hiring as free; the AI and the player now both pay. This cut the countries more than 20 ducats above the save from 51 to 22.

**A month is booked at the start.** In the 1444 save two days in, every ledger already holds 2× the monthly tables (Ottoman tax 21.374 = 2 × 10.687). In the 1445 save, 83 days and three month-ends in, tax, production, state and army upkeep hold four months: Mercator had 3,630 tax against the save's 4,818. Mercator now books one month at startup: tax, production, gold and trade in; army, fleet, fort and state upkeep out. This is inferred from the ledgers; the call in eu4.exe is not traced. `MERCATOR_NO_START_MONTH` turns it off.

After the change, the 83-day totals match: tax 4,827 vs 4,818, production 1,303 vs 1,302, army 3,133 vs 3,153, state 402 vs 403, gold 374 vs 373. Treasuries within 1 ducat rose from 93 to 135 of 665.

**The start's trade is doubled.** In the 1444 save two days in, the monthly table's trade is twice Mercator's start trade (median 1.97×, 5–95%: 1.80–2.17×, 382 countries), while tax (1.000) and production (1.003) match. The start booking therefore credits 2 × trade. The likely cause is the trade update running twice before the first booking, but this is inferred, not traced. With it, the 83-day trade is 1,871 against the save's 1,830 (1,519 before). Treasuries within 1 ducat: 182 of 665.

**Subjects pay their overlord.** Each month (and in the start booking) a subject pays `pays_overlord` of its subject type × the overlord's `vassal_income` × its own monthly tax. `pays_overlord` is 1 for vassals, 0 for marches and personal unions, 1.25 for eyalets; `copy_from` is applied, so appanages and daimyos pay like vassals. `vassal_income` is 0.1 from `base_values`, plus the legitimacy static's 0.1 scaled by (legitimacy − 50) / 100, plus government reforms. The payment books under the subject's expense slot 21 and the overlord's income slot 5. Checked against the 1445 save's ledgers:
- Muscovy's vassals: 0.1384 of their tax (0.1392 predicted at legitimacy 89.2);
- the Japanese daimyos: 0.148 (Ashikaga at legitimacy 99.97);
- the Timurids' vassals: 0.469 (0.1 + `iqta`'s 0.33 + 0.039);
- papal and republican overlords: 0.099.

Most subjects' 83-day totals match to the third decimal.

Not modelled: liberty desire, which Mercator lacks. Five subjects pay nothing in the save (Syria, Transoxiana, Khalkha, Sirhind, Gondwana, about 15 ducats in Mercator), and five paid only the last one or two months (Afghanistan, Farsistan, Janjira, Bundelkhand, Kalpi). This matches EU4's rule that a subject at 50% liberty desire or more does not pay, but that is not traced. Totals: 89 in Mercator against the save's 74; the ~15 gap is the five non-payers.

**A dropped locked reform leaves its level vacant.** At the start, history reforms whose potential fails (missing DLCs) are dropped (`preview_start_validate_reforms`). In the 1445 save, 51 of them (`mandala_reform`, `nayankara_reform`, `gond_kingdom`, `margraviate_reform`, `kalmar_union`) were replaced by the AI: Ayutthaya has `plutocratic_reform`. Only France's `feudal_france_reform` left `""` in its reform stack, and it is the only one with `lock_level_when_selected = yes`. Such a level stays vacant but counts as filled (`preview_country::vacant_reform_levels`), so the AI does not refill it. Mercator had given France `feudalism_reform` (vassal_income +0.25), so its appanages paid 0.4 of their tax instead of 0.15.

The appanages' 83-day total in the save is 6.67 months at the last month's rate. That fits France paying 0.35 for the first two bookings: the reform would have been dropped after the 1 December booking, not at the start. Mercator drops it at the start (Orléans: 1.58 in Mercator against 2.63 in the save).

What is still missing, from the same comparison:
- raising armies: 2,190 ducats across 189 countries, none in Mercator;
- debasing: 37 countries vs 1;
- vassal payments: ported, below;
- events: 411 vs 82;
- rooting out corruption: 25 across 116 countries;
- advisor hiring: 89 countries vs 69.

## Selected province glow

EU4 doesn't recolour the selected province's borders or outline the selected country. The border pass (`FUN_1412ddf00`, which feeds `gfx/FX/border.shader`) gives each border mesh a glow:
- **Colour (`GLOW_COLOR`):** from a table filled by `FUN_1412dca80`. Entry 1, the selection, is `BORDER_COLOR_SELECTION` (1, 0.8, 0, 1).
- **Strength (`GLOW_AMOUNT`):** for the selection, 0.8 + 0.15 × sin(2.5 × t), with t in seconds. The band swells and fades over a period of about 2.5 seconds.
- **Other glows:** types 8–10 (temporary highlights) fade out over a second, and type 11 is a steady 0.9.

In the shader, glow = smoothstep(0, 1, GLOW_AMOUNT − |v − 0.5|) across the strip. It is added to the border texture's colour, less 0.35 × that texture's alpha, and the alpha becomes max(texture alpha, glow − 0.2).

**Where it lands:**
- **Internal edges:** a gold band about one map texel wide.
- **Country edges:** the glow falls on the country ribbon and leaves a narrow pale core over it.

**Mercator:** `selection_program` in `world_preview_boundaries.hpp` draws a strip half a texel to each side of the selected province's land, coast and lake edges, with EU4's pulse and colour. Bloom and grading are not reproduced, so the edge softness and the paler core were fitted by eye to live views of Paris and Troyes at about 20 px per texel. `MERCATOR_ARMY_SELECT=1`, added to the army study, captures the glow at its low and high points.

## Fleet and fort maintenance

**Fleet (`FUN_1403c6010`).** For each ship type, the monthly cost is:
- the unit cost of that type (`FUN_140348330`: base 50 / 20 / 10 / 12, times the country's cost modifiers);
- times `HEAVY_SHIP_MAINT_FACTOR` 0.10, `LIGHT_SHIP_MAINT_FACTOR` 0.03, `GALLEY_MAINT_FACTOR` 0.04 or `TRANSPORT_MAINT_FACTOR` 0.04;
- divided by 12;
- times (1 + the naval maintenance modifier);
- times (1 + `NAVAL_TECH_MAINTENANCE_IMPACT` 0.02 × the technology level).

The land cost (`FUN_1403c6970`) has the same shape, with `LAND_MAINTENANCE_FACTOR` 0.25. Each type has its own factor, which is why no single factor fitted the save before.

**Fixed point.** Each province's cost is truncated to 0.001, since the game counts money in thousandths. Single-province countries show it directly: 14 development in the capital area costs 0.0245 by the formula, and the save shows 0.024.

**Check against the 1445 save:** with the province's `local_state_maintenance_modifier` (trade goods, buildings) and the truncation, 526 of 665 countries match to the thousandth and 641 are within 2%.
- **With base costs:** within 2% for navies built on heavy ships (France 1.435 against 1.444, England 3.89 against 3.948).
- **Navies of light ships:** high by up to about 25%, because the unit cost carries ship-cost modifiers from ideas, which Mercator doesn't model.

**Forts.** One ducat a month per fort level of each fort building (`fort_15th` costs 1), times (1 + `fort_maintenance_modifier`). This is exact for 128 of the 154 countries that pay for forts in the save; the rest carry modifiers, such as Ming's −20% (9.6 for 12 forts). Later forts are taken to cost their level (2–4); none exist in 1444.

Mercator charges both every month, alongside land upkeep (`preview_naval_upkeep`, `preview_fort_upkeep`).

**When the AI mothballs (2026-12-05).** Mercator now mothballs after both start bookings, which only the treasury is credited for. So a one-fort AI country pays 1 + 1 at the start and then 0.5 from December. The 1445 save's rolling table holds both start bookings, December and January: 1 + 1 + 0.5 + 0.5 = 3.0 for 40 such countries. Mercator's ledger holds the first start booking, December, January and February: 1 + 0.5 + 0.5 + 0.5 = 2.5. The 0.5 difference is the swapped booking, not a cost. Treasury within 1 ducat (comparison mode, seed 3) went from 294 to 301. Mothballing before the second start booking credited it at half. An earlier trial mothballed only after the December booking, which paid December in full and cost treasury matches. Separately, 12 countries pay 4.0 in the save (never mothballed) where Mercator mothballs.

## State maintenance

`FUN_140a27d90` computes each owned province's monthly cost as `STATE_MAINTENANCE_DEV_FACTOR` (0.007) × development, times one plus the sum of:
- the province's and the country's state-maintenance modifiers (`in_capital_state` −0.5 in the capital's area, reforms, ideas, buildings);
- `STATE_MAINTENANCE_CONTINENT_FACTOR` 0.25 when the province is on another continent from the capital;
- `STATE_MAINTENANCE_CULTURE_FACTOR` 0.25 when its culture is not accepted;
- `STATE_MAINTENANCE_DISTANCE_FACTOR` 0.001 × the distance to the capital.

The result is at least 0. The province edicts' `EDICTS_COST_INCREASE` multiplies the base when an edict is set.

The distance (`FUN_14088a390`) is great-circle, converted to map pixels (5632 to 360°). It becomes the straight-line pixel distance when the game is set to Cartesian distances.

**Check against the 1444 save:** with `in_capital_state` the only modifier applied, the median country is 1.3% high and 169 of 665 are within 1%. Poland is exact; France is 1.678 against 1.626. Mercator uses `preview_state_upkeep`, with positions from `positions.txt`.

## Country history effects and the saves' DLCs

- **History effects at the start.** Effects in country history up to the start date run at the start through the event effects: `add_prestige`, `add_army_tradition`, `change_estate_land_share` and its scripted `*_land_share_effect` forms, `add_truce_with`, and `if` blocks.
  - Mercator: `preview_run_history_effects`.
  - Ming's `add_prestige = 45` gives the 1444 save's 50 prestige.
  - Ming's Domination `if` gives Canton 25 autonomy and Huaiqing and Beijing 10.
  - Army tradition matches 468 countries, from 462.
- **Autonomy the game sets at the start.** The 1444 save has more start autonomy than history explains: Canton has 28.5, and Åbo, which has no autonomy in its history, has 1. Values of 1, 2, 3.5, 5 and 6 are common.
  - **The rule (fitted to the 1444.11.13 save, not traced).** Start autonomy = the history's `add_local_autonomy` + M × (culture + religion + cores), at most 100:
    - culture: 0 for the owner's primary culture, 2.5 for an accepted culture, 5 otherwise;
    - religion: 5 when the province's religion is in another group from the owner's;
    - cores: 1 for each other country's core on the province;
    - M: 2 when the owner is rank 1 (a duchy), otherwise 1.
  - **Fit.** Exact for 2163 of the 2472 owned provinces; Mercator's start, with the save's DLCs, matches 2051. The misses are mostly provinces whose owner changed on the start date (100) and DLC history blocks (Ming, Aragon, Lithuania).
  - **Capitals.** They keep the value in the save (Edirne 8.5); it counts as 0 wherever autonomy is used (`CAPITAL_MAX_AUTONOMY`).
  - **Decay (`preview_autonomy_month`).** Each month autonomy changes by the owner's `global_autonomy` (rank 2 −0.025, rank 3 −0.05, reforms, ideas), plus the static `peace` (−0.1) when not at war. Between the saves that is 0.3 for duchies, 0.375 for kingdoms and 0.45 for Ming. Three months of it from Mercator's start match the 1445.1.20 save exactly for 2270 of 2472 provinces (1262 without). Province `local_autonomy` modifiers and minimum autonomy are not applied.
  - **Effect against the 1445 save.** Manpower within 1%: 577 (from 556). Sailors: 536 (525). Tax within 1%: 396 (388). Production within 2%: 343 (325). Gold: 26 of 32 (23).
  - `MERCATOR_PROVINCE_DUMP=ALL` writes each province's autonomy and unrest parts.
- **DLCs.** The two reference saves were made under different DLCs:
  - England1444_11_13 used 21 DLCs, including Domination, Dharma and Emperor.
  - France1445_02_02 used 6 DLCs, as does the user's current launcher setup (game.log).
  - Compare start values with `MERCATOR_DLCS=<the 1444 save's meta>`.

## Estate loyalty drift

- **Monthly step.** `FUN_14037c730` moves loyalty by the rate from `FUN_1407191a0` without passing the equilibrium, clamped to 0..100.
- **Rate.** A year's change is +-`ESTATE_LOYALTY_DECAY_BASE_MIN` (2) + (`BASE_MAX` 5 - `BASE_MIN`) x 0.02 x (equilibrium - loyalty), divided by 12 each month.
- **Equilibrium (`FUN_140719280`)**, the sum of the following, clamped to 0..100:
  - `ESTATE_DEFAULT_LOYALTY` (30);
  - 100 x `all_estate_loyalty_equilibrium` (modifier 0x1bf);
  - timed estate loyalty modifiers (shown with `ESTATE_MOD_EXPIRY`);
  - the estate's `loyalty_modifier` blocks whose triggers hold;
  - 100 x each of the estate's loyalty modifiers (`FUN_14071a2d0`; `common/estates_preload` `modifier_definition` type = loyalty, e.g. `church_loyalty_modifier`, gated by its trigger);
  - `ESTATE_DISLIKE_ALLIANCE_ON_VC` x 100 for some allies.
- **Privileges.** A privilege's `loyalty = 0.1` raises the equilibrium by 10.
- **Check against the 1445.1.20 save.** With the save's privileges added at their grant dates, Sweden, Denmark, Norway and Gotland come within 0.02 when the yearly rate is spread over days. Many other estates are 0.2-0.35 higher, for an unidentified reason. Jumps of +-10-35 are one-off events.
- **Mercator (`preview_estate_loyalty_month`).** Not ported: timed modifiers, privileges (the AI grants them) and the alliance term. Undecided triggers count as false.

## Start loyalty, land seizure and the theocracy heir (2026-12-05)

- **Start loyalty is 50 (inferred).** Countries that did not seize land hold about 50 in both saves (1444: 18 of 20; 1445: 17 of 25 at 50, the rest above), the seizers about 30. `ESTATE_DEFAULT_LOYALTY` (30) is the drift's base, not the start value. Mercator started at 30, which matched the seizers only because it also ignored seize land's `add_estate_loyalty = { estate = all loyalty = -20 }`. Both are now ported (`estate = all`: every estate the country has).
- **`estate = all` in `estate_loyalty` / `estate_influence`** means every estate (inferred: seize land spawns its rebels only when not all estates hold 30; the 1445 save's seizers near 30 have none, the seven with an estate at 15 do). `less_than = yes` is now read.
- **The crown land interactions run daily** (the 1445 save: 453 seizures on 1444.11.12, the first day; the heirless theocracies on 11.13–14). Mercator ran them in the monthly AI pass, first on 12.1.
- **`on_heir_needed_theocracy`** fires for a theocracy with no heir; `theocracy.1` (no `ai_chance`: options weigh 1 each) gives an heir, prestige +10, devotion −5 and ±15 loyalty to two estates by option. All 22 of the save's heirless theocracies with the heir attribute took it on 1444.11.12; the save keeps the option as `theo_*_flag`. Fired daily here (the event's trigger keeps it from repeating; the cadence in eu4.exe is not traced). Comparison mode: `tools/eu4_parity/rolls_options.py` writes `option TAG theocracy.1 k` lines, and the AI takes that option.
- **`army_size = N`** is read as N regiments (inferred). With an heir, seize land's ×0.2 (not all estates at 50, and `NOT army_size = 6`) decides it: the theocracies with 6 regiments seized (Münster, Trier, Utrecht, Liège), those with 5 did not (Augsburg, Alsace, Mainz, Salzburg, Verden, Magdeburg), as in the save. Earlier, with estates at 30, the same reading would have stopped most seizures, which is why it was left undecided.
- **`add_named_unrest`** is ported as base unrest (the save's `estate_land_seized` 10 on 1444.11.12 is 9.751 after three month ends, UNREST_DECAY / 12 each).
- **Open.** Seize land's unrest and rebels (`spawn_rebels_seize_land_switch` → `seize_land_effect`) need script variables, `num_of_owned_areas`, `area_for_scope_province` and `highest_supply_limit_in_area`, which Mercator lacks; in the save 16 provinces of 7 countries have it (Münster, Trier, Liège, Utrecht, Livonia, Aceh, LXA). Würzburg seized as a merchant's son yet holds 31/31/31, unexplained.
- **Personal deities in the rolls file.** Hindu and Norse countries roll a deity at the start (`preview_start_deities`); Surya gives +10% tax, Buddha heathen tolerance +2. `rolls_options.py` also writes `deity TAG key` (71 in the 1445 save), taken in place of the roll (the dice still roll, to stay in step). Comparison mode seed 3: tax 576 → 584, treasury 285 → 286, production and unrest unchanged.
- **Royal marriages and legitimacy.** Forming a royal marriage costs each side 2 legitimacy if its prestige is above the other's (`FORM_MARRIAGE_HIGHER_PRESTIGE`) and 3 if its legitimacy is (`FORM_MARRIAGE_HIGHER_LEGITIMACY`), read before the change (`preview_form_royal_marriage`). The 1445 save holds 230 marriages formed after the start; of the 413 countries in none, 404 keep their start legitimacy, and the others' losses are sums of 2 and 3. Mercator's AI does not propose marriages (the foreign minister is not ported), so comparison runs replay the save's (`marriage A B date` from `rolls_options.py`). Seed 3: legitimacy exact 467 → 506, unrest 335 → 344, tax and treasury unchanged. Most of the remaining 2-point misses are prestige: the save's Bosnia, Palatinate and Baden hold 6.8–9.9 prestige against Mercator's 4.9, so they lose 2 for being above their partner (the open prestige groups, below).
- **Ruler deaths in the rolls file (2026-12-05).** `death TAG date adm dip mil heirless` (`rolls_options.py`): a `monarch={ }` entry in a non-republic's history after 1444.11.11, with the new ruler's skills; heirless 1 when the new ruler is not the last heir the history names (the heir died first, so the dynasty changes). Comparison runs kill the ruler on that day (`preview_kill_ruler`), set those skills and the `ruler` line's personalities (the new ruler's), and draw but ignore the natural-death rolls, so the dice stream is unchanged. The 1445 save has 7: Athens, Avaria, Loango, Lundu, Janjira, Kandy and Chiang Phai (Genoa's entry is an election). All 7 now hold the save's legitimacy (about 20, LEGITIMACY_DYNASTY_CHANGE) and stability -1; Athens' and Avaria's unrest match exactly. Loango, Lundu, Janjira and Kandy are still 1.5-2.5 more restless than the save (open).
- **Negative stability's sign (fixed).** `preview_set_stability` scaled the stability statics by |stability|, so -1 gave negative_stability's global_unrest -2 (and interest -1, legitimacy +1) instead of +2 (+1 interest, -1 legitimacy a year). EU4 scales level statics by the signed level. In the 1445 save, the 14 countries at -1 where Mercator has 0 are exactly 2 less restless in Mercator; the ones at -1 only in Mercator went from 2 too low to 2 too high.
- Comparison mode, seed 3 (both changes): tax within 2% 582 -> 584, production 596 -> 599, unrest 400 -> 402, treasury within 1 ducat 280 -> 280. The plain run is unchanged (539 / 522 / 303 / 270).
- **Rolled trade goods in the rolls file.** The 815 provinces whose history has `trade_goods = unknown` get a good at the start (`preview_assign_unknown_goods`); 20 owned ones differed from the save (Yaqui livestock against fish ...). `rolls_options.py <save> <EU4 folder>` writes `goods PROVINCE key` (EU4 ids, matched to the profiles' `original_id`). Seed 3: production 492 → 500, treasury 286 → 287, tax 584 → 581 (Mazovia, Sirhind, Nagpur and others move both ways with the dice).
- **AI personalities in the rolls file.** `aipersonality TAG key` (the save's `ai={ personality }`, 665 countries) replaces the start draw. Seed 3: tax 581 → 580, production 500 → 499, treasury 287 → 288, unrest 344: no measurable effect over 83 days.
- **Result, comparison mode seed 3** (against the debase commit): estate loyalty within 1 point 1,275 → 1,305 of 1,499, estate land 1,426 → 1,433; the theocracies' loyalty now within 1 (Münster 45.9/30.7/15.9 against 45.7/30.5/15.6, Teutonic Order 64.4/49.4/35.6 against 65.2/49.4/35.7). Treasury within 1 ducat 282 → 285; tax 579 → 576, production 499 → 492, unrest 338 → 335. The tax and production losses are dice: the shifted random sequence fires the Neumark sale (`flavor_brapru.15`, 20-month MTTH; Teutonic Order −5.5% tax, Brandenburg +6.6%), an event for MSY (burghers +14) and others; the rules changed only the estate terms.

## Province trade power

- **Formula.** 0.2 × development + the centre of trade's power (5 / 10 / 25) + flat terms, × (1 + 0.25 when coastal + 0.02 × the owner's mercantilism + modifiers) × (1 − 0.5 × autonomy), with capitals at 0. The last factor is `local_autonomy_multiplicative`'s `province_trade_power_modifier` −0.5.
- **Mercantilism.** Mercator used 10 for every country. Memmingen's 25 gives the 1445 save's 3.900 = 0.2 × 13 × 1.5.
- **Trade goods' province blocks.** `province_trade_power_modifier`: fur, tobacco and dyes +0.1, cloves +0.2. `province_trade_power_value`: silk +2. With them 2149 of 2472 provinces match exactly (1982 without).
- **Against the 1445.1.20 save.** With three months of autonomy decay from Mercator's start, 1982 of 2472 provinces match exactly (1294 before both fixes). Trade income within 5%: 132 of 665.
- **Home node power.** `TRADE_CAPITAL_POWER` (5), plus caravan power (development / 3, within 2..50) only when the node is `inland = yes` in common/tradenodes. Mewar's home Gujarat has its province power + 5; Rwanda's inland African Great Lakes has + 5 + 6. Home power now matches for 73 of 80 countries with neither ships nor merchants (55 before), and node retention within 0.05 for 34 of 77 nodes (25). Trade income within 5% fell from 132 to 124: the save's countries mostly have a merchant at home (+2), which the AI places in the first days, and the old caravan power had been offsetting it.
- **Demand factor.** A country's node `val` is `max_pow` × `max_demand`. `max_demand` is 1 + its `global_trade_power` (prestige's 0.15 at 100, ideas), + 0.1 in its home node (`TRADE_POWER_HOME_BONUS`), halved when it collects away from home. Examples: Sweden 0.996 everywhere and 1.096 at home; England 1.067 / 1.167; Naples 0.497 collecting in Venice. Applied before the inland caravan fix, trade income within 5% fell from 132 to 123. Applied after it, the result is 126 (from 124), with production 393 and node retention 32 of 77 (34). It is applied.

## Government factions (modelled)

**Now modelled** (`preview_start_factions`, `preview_sync_factions`, `preview_ai_faction_boost`, `preview_start_ai_personalities`).
- **Start.** The factions come from the reforms' `faction:` attributes, at 40 / 30 / 30. The faction with the most influence applies its modifier.
- **The AI boost (traced, `FUN_140158d20`, monthly).** It picks the faction of the monarch power its AI personality favours:

  | Personality | Faction power |
  |---|---|
  | `ai_capitalist`, `ai_balanced` | ADM |
  | `ai_diplomat`, `ai_colonialist` | DIP |
  | `ai_militarist` | MIL |

  - When that faction is not in power, it gets +10 for 10 of that power; the others lose 5 each.
  - The 1445 save matches: balanced or capitalist VEN, GEN, RAG, PSK, NOV and HSA at 35/25/40, and diplomat Ming at 35/40/25.
- **AI personalities.** They are now drawn at the start from `common/ai_personalities` chance blocks.
  - The draw is random, and its mix differs from the save: Mercator 120 militarist against 203, 215 diplomat against 148. Some chance triggers (rivals, wars) are not decided at the start.
- **Effect at 70 days.**
  - Ming's province trade power is 0.99 of the save (0.91 before).
  - Province trade power is exact for 2192 of 2472 provinces (2162).
  - Manpower within 1%: 568 of 665 (565).

**What they give.** Merchant republics (`mr_aristocrats`, `mr_traders`, `mr_guilds`) and Ming (`temples`, `enuchs`, `bureaucrats`) have factions (common/factions). The faction in power gives its modifiers, and they explain several remaining gaps against the 1445 save:
- `mr_guilds` gives `global_manpower_modifier` −0.1, so Ragusa, Genoa, Pskov and Lübeck have 0.9 × Mercator's manpower. It also gives `global_trade_goods_size_modifier` +0.1, part of Novgorod's and Pskov's own goods bonus.
- `enuchs` gives `global_prov_trade_power_modifier` +0.1: Ming's province trade power is 8–10% above Mercator's.

**In the saves.**
- 1445.1.20: every merchant republic has the guilds at about 40 (aristocrats 35, traders 25); Ming has the eunuchs at 40.
- 1444.11.13: two days in, the leading faction already differs by country (Ragusa and Lübeck traders, Genoa aristocrats, Pskov, Novgorod and Venice guilds).

**Traced.**
- `FUN_14037e130` (the start): each faction gets 40, or 30 when there is more than one, through `FUN_14037de80`.
- Later changes come only through `FUN_14037de80`: events' `add_faction_influence` (`FUN_140671850`) and power spending's faction boost (`FACTION_BOOST_SIZE` 10, case 0x17 of `FUN_14094fcb0`, which the AI uses).

**Not ported.** No monthly drift was found, so the split in the saves comes from events and AI spending.

## Trade goods' province modifiers

Each good's `province = { }` block applies to the provinces producing it (common/tradegoods/00_tradegoods.txt). They now go through `preview_province_local` with the buildings and province modifiers (force limits and state maintenance add them themselves):

| Good | Modifier |
|---|---|
| fish | `local_sailors_modifier` +0.25 |
| cocoa | `local_manpower_modifier` +0.10 |
| glass | `local_production_efficiency` +0.1 |
| gems | `local_tax_modifier` +0.15 |
| incense | `trade_value_modifier` +0.1 |
| wine, sugar | `local_unrest` −1 |
| cloth, cotton | `local_development_cost` −0.1 |
| chinaware | `local_autonomy` −0.1 (a monthly change) |
| wool, salt, copper, iron, slaves, tea, spices, coffee, tropical wood, livestock | their own `local_` terms |

The fish term accounts for the unexplained 1.25× sailors of the 1445 save (Hamburg 1425 against 1140, Bremen, Verden, the Irish lordships). Against the 1445 save, run with that save's DLCs (`MERCATOR_DLCS`): sailors within 1% 612 of 665 (537), production within 2% 403 (394), tax 504 (494), manpower unchanged (577). Since 2026-12-01 21:52 the user's game.log is empty, so Mercator enables every installed DLC by default, and comparisons with the saves need `MERCATOR_DLCS=<the save's meta>`. `trade_value_modifier` (incense) and chinaware's monthly autonomy are not applied. A good's `modifier = { }` block (fish: `global_sailors_modifier` 0.25) is the bonus for leading its trade, which is separate.

## Trade power propagation upstream

- **Rule (`FUN_140b5fd20`, the node power tooltip).** A country's power in a node, / `TRADE_PROPAGATE_DIVIDER` (5), goes to each node that sends trade into it. It is dropped when below `TRADE_PROPAGATE_THRESHOLD` (2).
- **What propagates.** Only province power, as the save shows. It does not propagate again from upstream.
  - The 1445 save's `already_sent` is that amount: the Aztecs' `province_power` 21.181 in Mexico gives 4.236, the Aztecs' `max_pow` in Rio Grande.
  - A node's `val` is `max_pow` × `max_demand`.
  - It holds for 221 of the 230 entries of countries without their own presence in a node. The rest look like merchants or ships.
- **Effect.** That power does not collect there, so it pulls trade downstream: more value reaches the end nodes. Venice now has 8.0 against the save's 10.4 (5.6 before); the English Channel 12.6 against 16.3.
- **Reading the save.** A node's `current` is its total × `retention`.
- **Against the 1445 save.** Node totals within 10%: 30 of 77 (20). Retention within 0.05: 27 (17). Trade income within 5%: 118 of 665 (90). Production within 2%: 389 (381).
- **Mercator.** Trade is now recomputed at the start (load) from the start's goods.

## Merchant republics' goods bonus

- **Rule (`FUN_14095e190`, the province modifier update).** Each province gets `bonus_from_merchant_republics` (`trade_goods_size_modifier` 0.5), scaled by the summed share of its trade node held by merchant republics other than its owner. A merchant republic is a country with an `is_merchant_republic` reform.
  - A country's share is `FUN_140b573a0`: its node power (`val` in the save) / the node's `total`, kept within 0..1.
  - When the owner is a trade-league member, the static is `bonus_from_merchant_republics_for_trade_league_member` (1.0) instead.
  - The same function adds `trade_company_bonus` (static offset 0x920), scaled by `FUN_140b60340`.
- **Check against the 1445 save.** Ferrara, Mantua and Urbino produce 1.266 × base goods, from Venice's 137.329 of the Venice node's 257.246 (0.534 × 0.5). Lucca, Siena and Modena get 1.094 from Genoa's 0.188. The rule is exact for 307 of 388 countries whose provinces lie in one node.
- **Which countries count.** The list is gamestate `+0x1d30`, built by `FUN_14075f110`: countries that exist and whose government passes two attribute tests, `FUN_1407acfa0` (offset 0x110) and `FUN_1407acec0` (offset 0x140, gated by a DLC flag). The offsets are not mapped to names. Fitted: the reforms with the merchant republic factions, so `veche_republic` and trading cities count. Tver and Yaroslavl are 1.207 in the save, against 1.199 predicted from Novgorod's and Pskov's shares. Counting the free cities fits worse. Production within 2% rose to 372.
- **Plutocratic monarchies count too** (corrects the earlier fit, which ran at the start date).
  - **Where it showed.** The 1445 save's Asian trade nodes are 12–45% above their goods × price: the Moluccas 1.447, Comorin Cape 1.363, Burma 1.330, Gulf of Siam 1.288, Malacca 1.224.
  - **The prediction.** Counting `plutocratic_reform` countries, with the save's own node powers, predicts Malacca 1.224, Burma 1.320, Gulf of Siam 1.306 and Comorin Cape 1.328.
  - **Why the start-date fit missed it.** Most of these countries do not hold the reform at the start. With this save's 6 DLCs, history's `mandala_reform` (Leviathan or Dharma) and `nayankara_reform` (Dharma) fail their potential, and the level is left empty. The AI fills it within days with its best-weighted reform: `plutocratic_reform` (ai 0.75) beats feudalism and autocracy (0.5). The save's reform history shows both, for example AVA `{ "mandala_reform" "plutocratic_reform" }`. The player (France) keeps an empty level, `""`.
  - **Effect after 30 days (`MERCATOR_CLOCK_PROFILE=30`).**

    | Measure | Without | With |
    |---|---|---|
    | Production within 2% | 404 of 663 | 469 |
    | Trade within 5% | 125 of 665 | 143 |
    | Node local values within 2% | 41 of 80 | 48 |

  - **Compare at the save's date.** The save is about 70 days after the start, so run `MERCATOR_CLOCK_PROFILE=70`. With the AI merchants (2c3891c) at 70 days:

    | Measure | Result |
    |---|---|
    | Production within 2% | 463 of 663 |
    | Trade within 5% | 148 of 665 (median ratio 1.019) |
    | Node local values within 2% | 46 of 80 |

  - **Saxony is timing, not a rule gap.** On the first day, Bohemia's `on_startup_effect` fires `flavor_boh.15`, which adds devastation: bohemia_area 50, erzgebirge_area and moravia_area 20. The 1444 save shows exactly these values. Devastation's static applies monthly (`trade_goods_size_modifier` −2 × the share). At 70 days Saxony's local value is 4.246, against the save's 4.404. The load-time dump showed 5.206.
  - **AI trade leagues.** The 1445 save has 11 leagues the AI formed in the first 70 days: MPA+BPR, MKS+BLI, YOR+KLH, KOC+MAD, MGD+MNA, SUN+BLM, TAU+SDY, NOV+OKA, AYU+MPH, VIJ+MAB and VEN+KNI. Plutocratic monarchies, Novgorod and Venice lead them.
    - Members get `bonus_from_merchant_republics_for_trade_league_member` (1.0, not 0.5), and their power transfers to the leader. This accounts for part of the Asian gap. Mercator only has the history league (HSA).
    - The leader counts as a member and keeps its own power in the share (inferred): Lübeck's one province produces × 1.23 in the 1445 save (adm tech 0.02 + its 0.196 share of the Lübeck node at 1.0). Leaving its own power out, as for other merchant republics, gave × 1.02 (production 0.829 of the save; now 1.005).
    - **Joining.** The member asks (`CRequestToJoinTradeLeague`, diplomaticaction.cpp, `FUN_14058fd30` executes it). Its AI acceptance is `FUN_140591520`: the leader scores the requester with `FUN_1403a1a60(leader, requester, 0, …)`.
    - **Inviting.** The leader invites (`FUN_140593a00`, the same function with the invite flag).
    - **The score (`FUN_1403a1a60`, about 2,100 decompiled lines).** It has only these two game callers, so it is the trade-league acceptance score. Its terms:
      - ±1000 for the AI's enemy/friendly/neutral settings;
      - +50 `DIPLO_TRADE_LEAGUE_MORE` for a request;
      - −40 `DIPLO_NO_TRADE_LEAGUE_LEAD` for an invite, when `FUN_1407acd60` holds for the invitee's government;
      - then the usual `DIPLO_*` terms: opinion, trust, attitude, army and navy size, border distance, religion, rivals, and `DIPLO_TRADE_LEAGUE_SIZE`.
    - **Who asks whom (traced, `FUN_14013b460`, called for each other country `B` in the AI diplomacy pass `FUN_14013b810`).** For an AI country `A`:
      - **`A` asks.** This happens when `A`'s government fails `FUN_1407acd60` (a reform attribute at offset 0x130, gated like the trading-city test) and `A` is in no league. Then:
        - `B` must lead its league (`B` is the first member of its own league list, a lone country included);
        - gamestate `+0x1d48` (a per-country array) must be empty or nonzero for `B`;
        - a 1-in-75 roll (`rand % 75 == 0`) must pass;
        - `A`'s own score `FUN_1403a1a60(A, B, 1, …)` must be above 0.
        Then `A` queues a request to join, weighted by `FUN_1405915d0`: the leader's acceptance × `DAT_14233eda4` / 1000, at least `DAT_14233dbe4`, × `DAT_14233ed5c` / 1000 for the `ai_diplomat` personality, or 100000 in a special case.
      - **`B` accepts** when `FUN_1403a1a60(B, A, 0, …)` > 0.
      - **Otherwise `A` invites `B` instead** (`FUN_140592ca0`, then `FUN_140593ab0`).
    - **The score's terms in order (`FUN_1403a1a60`).**

      | Term | Points |
      |---|---|
      | AI enemy / friendly / neutral flags | ±1000 |
      | Personality traits | (from the traits) |
      | Request: `DIPLO_TRADE_LEAGUE_MORE` | +50 |
      | Invite: `DIPLO_NO_TRADE_LEAGUE_LEAD` | −40 |
      | Mutual vital provinces | −10 each |
      | Historical rival | −1000 |
      | Vassal under another | −1000 |
      | Dishonoured an alliance recently | −1000 |
      | Vital provinces | −10 each |
      | Blocked offensive calls | (count) |
      | Rivals' and enemies' allies | (subtracted) |
      | Powerful allies | (subtracted) |
      | Threatened by a rival | (not read) |
      | +20 / +20 / +10 terms | gated on `+0x1d48` and `+0x1fe4` |
      | Army size, navy size | (relative) |
      | Opinion | / 4 above a define, else −1000 |
      | Not the same religion / religion group | −10 / −20 |
      | `DIPLO_TRADE_LEAGUE_SIZE` | −10 per member |
      | Unlawful territory | (not read) |
      | Attitude | (not read) |
      | Royal marriage | +10 |
      | At war | −1000 |
      | Trust | (not read) |
      | Common rivals | (not read) |
      | Diplomatic reputation | (not read) |
      | Border distance | (not read) |

      Mercator has no inputs yet for several of these (AI attitudes and trust), so the port waits on them.
    - **More terms read (`FUN_1403a1a60`'s tail).**
      - **Attitude:** +50 for one attitude (vtable +0x30, likely friendly), −1000 (+0x18), −30 (+0x20), −20 (+0x48), at least −1000.
      - **Unlawful territory:** −20 per province with flag +0x958 & 0x20 that the target does not lawfully hold.
      - **Royal marriage:** +10.
      - **At war:** −1000 with a war ally of the target.
      - **Trust:** the relation's byte +0x1e: trust − 50; 2 × trust − 100 below 50; −1000 below 31. Trust starts at 50, so this is 0 at the start.
      - **Common rivals:** up to +10.
      - **Diplomatic reputation:** × 5 (modifier 0x85).
      - **Border distance:** −(distance − `DAT_14233dbc8`) / 5, halved inside a league.
      - **Opinion:** / 4 above `DAT_14233de94`, else −1000.
      - **Religion:** −10 for a different religion in the same group, −20 for a different group, when the game-rule byte +0x2420 +0xe9 is set.
      - **League size:** −10 per member beyond 5.
    - **Still unread:** the army and navy size terms, the +0x1d48 list (three +20/+20/+10 terms), the attribute `FUN_1407acd60` (offset 0x130) that decides who requests, and how often the AI diplomacy pass `FUN_14013b810` runs. Without these the 11 leagues cannot be reproduced, so the port waits.
    - **Since traced or identified.**
      - **Cadence.** The AI diplomacy pass `FUN_14013b810` runs every rand % 15 + 10 days (`FUN_14013d4c0`), over every country the AI knows.
      - **Thresholds.** The opinion threshold is `TRADE_LEAGUE_BREAK_OPINION` (−50). The distance threshold is `DIPLOMATIC_INTEREST_DISTANCE` (150). The request weight uses `DIPLOMATIC_ACTION_ALLIANCE_ACCEPTANCE_MULT` (3.0), at least `DIPLOMATIC_ACTION_BREAK_SCORE` (30), × `DIPLOMATIC_ACTION_PERSONALITY_MULT` (1.5) for `ai_diplomat`.
      - **Who requests.** The attribute at offset 0x130 is almost certainly `can_form_trade_league`. It is set (DLC-conditional) for exactly the merchant republics, trading cities, veche republics, and plutocratic and Arabic-plutocratic monarchies, which matches every leader in the save.
      - **What still blocks a faithful port.** Requests are queued with weights among the AI's other diplomatic actions (`FUN_140129b60` / `FUN_14012a7f0`), and they compete. In the save Venice's neighbours (Ferrara, Mantua …) never asked, and only the Knights joined. Reproducing that needs the AI's whole action-selection queue.
      - **The queue (`FUN_140129b60`).** Each pass the AI keeps its single best-scoring action, needing at least `DIPLOMATIC_ACTION_PROPOSE_SCORE` (50), and half the score is random (`DIPLOMATIC_ACTION_RANDOM_FACTOR` 1.0).
      - **Experiment, reverted.** The test ran league requests alone, with the traced terms and the others set to 0. It formed 10 leagues in 70 days, but none of the save's 11: NOR, RIG and others joined HSA; YAR joined NOV; NEV and OPL joined VEN; GRJ and BND joined ORI. Production within 2% fell from 472 to 463, so without the competing actions, base opinion and the missing terms, the pairs come out wrong.
  - **Ming, +7.5% unexplained.** Ming's own provinces need about +7.5% goods at 70 days: pure-Ming nodes give Beijing 1.076, Xi'an 1.071 and Hangzhou 1.077. Ming's factions, ideas, reform and estates carry no goods modifier, and its celestial decree block is empty.
  - **Still short.** The Deccan, Hormuz, the Gulf of Aden and Lhasa stay 4–10% low.

## Trade power: the home bonus, steering caravans, protected trade

Measured at 70 days (`MERCATOR_CLOCK_PROFILE=70`) against the 1445 save.

**Home bonus (traced, `FUN_1402f2610`, the TRADEPOWERBONUS tooltip).**
- It is 0.1 (`TRADE_POWER_HOME_BONUS`) per placed merchant that steers, at most 1 (`_MAX`).
- It is none (`TRADEPOWERBONUS_NONE`) when any placed merchant collects away from home.
- Mercator had a flat 0.1.
- In the save, home demand less the country's demand elsewhere is 0 for 309 countries (merchant at home, none steering), 0.1 for 167 (one steering) and 0.2 for 147 (two).
- Trade income within 5%: 179 → 218 of 665.

**Steering merchants bring caravan power (inferred, not traced).** The caravan power is development / 3, within 2–50, × (1 + `caravan_power`).
- It applies when the node or the country's home node is inland.
- 468 of 499 steering entries fit max_pow = province + ship + transfers + 2 + upstream propagation + caravan. Examples: ENG in Champagne, VEN in Wien and LIT in Crimea get 50; TIM in Samarkand 47.33.
- Collecting merchants get none.
- Trade within 5%: 148 → 164.

**The AI's light ships protect trade (observed, not traced).**
- The 1444 save has no ship power in any node.
- By the 1445 save, 215 of 229 AI countries with light ships protect trade, 209 of them in their home node (HOL: 10 cogs, 20).
- Mercator puts every AI navy holding ships with trade power on the mission (`preview_ai_protect_trade`).
- Trade within 5%: 164 → 179.

**Not solved.**
- **Upstream propagation goes too far.** Mercator propagates province power into upstream nodes the save leaves empty: ENG in the Ivory Coast and Chesapeake Bay, CAS in the Caribbean. That is 129 entries, 881 power.
- **A trade-range gate didn't work.** Gating on trade range (the tech's `trade_range` in map pixels from owned provinces) cut 57 of them but lost 156 real ones, so it was reverted. Discovery is the next candidate.
- **Traced since: propagation (`FUN_140b4b170`, per node N).** For each upstream node U and each country with power in N:
  - It needs U's per-link byte for the link U→N (node +0x70, a vector sized to U's outgoing links, cleared each update by `FUN_140b51360`) to be 1. Otherwise nothing propagates along that link.
  - The amount is `FUN_140b5fd20`: the country's power in N (+ a modifier 0x10e term) / `TRADE_PROPAGATE_DIVIDER`, 0 below `TRADE_PROPAGATE_THRESHOLD`.
  - The amount is divided by 1 + the number of N's other upstream nodes where the country holds a home node, a collecting merchant or a steering merchant (and which are outside the +0x2228 table). An entry field +0x5c caps it.
- **What the save shows about the flag.** Of 140 links with a candidate, 120 carry propagation and 20 do not. The 20 are mostly ocean routes into Europe and the Pacific (Caribbean→Sevilla/Bordeaux/Chesapeake, Ivory Coast→English Channel/Bordeaux/Sevilla, St Lawrence→North Sea/Bordeaux, Polynesia→Nippon/Australia/Panama), plus Katsina→Tunis.
  - All 20 have a zero steering share in the save. But so do 15 links that do propagate, so the share is not the rule.
- **The flag (traced, `FUN_140b4dd80`).**
  - The link U→N is set active when some country with power in N has discovered U's location province: its discovered-by bitmask at province +0x5e0, when the province's 0x10 flag says it tracks discovery.
  - Ported, with history `discovered_by` or ownership standing in for discovery.
  - Extra power entries against the save: 129 → 72. Trade within 5%: 218 → 223.
  - Most of the rest are AI merchant placements that differ from the save, such as SAV steering in Rheinland instead of Alexandria, and ORL, SWI and LOR in Saxony.
  - **Tried and reverted: value flow along active links only.** The test sent value only along active links, and kept everything when a node had none. The save does keep everything in the Caribbean, the Ivory Coast and the Cape. But trade within 5% fell from 219 to 203, and kept value within 5% from 41 to 37 of 80, so value flow does not follow this flag as propagation does.
- **Trade leagues.** History's `alliance = { trade_league = 1 }` blocks (Hanseatic_League.txt) are trade leagues, not alliances: the 1444 save lists the members as HSA's `extended_allies`, and its `allies` is empty. The 1444 league is HSA with OLD, HAM, RIG and BRE. The history's landlocked members (LUN, MAG) are left out; requiring a coastal province is inferred.
  - **Power transfer.** A member transfers half its node power to the leader in every node where the leader has power. In the 1445 save, Hamburg gives Lübeck 37.640 of its 75.381 there; Bremen, Riga and Anhalt do the same elsewhere.
  - **Share.** `FUN_140b573a0`'s share is the country's value plus transfers in, minus transfers out: Lübeck has (51.406 + 71.332) / 624.828 = 0.196. That gives the non-members of the Lübeck node 1.097 (0.5 × 0.196), and the members Hamburg and Bremen 1.196 (1.0 × 0.196).
  - **Leader static.** The leader gets `scaled_trade_league_leader` × the league's size with itself: Lübeck's sailors 6020 = 1020 + 5 × 1000. Its manpower (14.175 thousand) does not fit as well.
  - **Mercator.** Leagues need Mare Nostrum. Production within 2%: 381 of 663.
  - **Enforced transfers at the start.** The 1444 save's `transfer_trade_power` entries (amount 0.5, `is_enforced`) are the league members and the vassals of merchant republics: Naxos to Venice, Sofala to Kilwa. A subject type's `transfer_trade_if_merchant_republic` (vassal) or `transfer_trade_power` (colony, eyalet ...) makes it transfer; `copy_from` is applied. Venice receives Naxos's half even in Crimea, where it has no power of its own, so Mercator transfers in every node where the subject has power.
- **Not explained.** Novgorod's and Pskov's own higher ratios.
- **Mercator.** Uses its own node trade power. Trade leagues are not modelled. Production within 2% rose from 343 to 366 of 663.
- **Flat goods from province triggered modifiers** (Sweden's `stora_kopparberget_modifier` +5) count one for one and are evaluated at the start.

## Gold mines and flat goods

Checked against the 1445 save; not traced in eu4.exe.

- **Flat goods.** A province modifier's `trade_goods_size` adds goods before the goods-size multiplier. Yemen's 0.2 x 10 base production plus coffea_arabica's 3 is 5 goods; the save's `produced_goods_value` is 6.345, the same x1.27 as the other countries in its cluster.
- **Gold.** Gold (`goldtype`, base price 0) earns no production. It pays gold income (income table slot 3): goods produced x `GOLD_MINE_SIZE` (40) x (1 - autonomy), with the capital at autonomy 0. That is 8 a year per base production, and 23 of 32 gold countries match within 2%. The misses are autonomy gained during the year, Bohemia at war, and Cajamarca's 28 per base production (a modifier, not modelled).
- **Goods-size bonuses not modelled.** Many countries produce 1-90% more goods than the base formula. Some sources are known: the AI's `estate_burghers_tropical_mod` privilege and mission rewards such as `ara_gen_goods_mod`. Others (1.005-1.015 for Catholic HRE minors, 1.044, 1.1 for some natives) are not identified.

## Force limits and the starting armies and fleets

**Force limits (`FUN_140347b60` land, `FUN_140347dd0` naval).** The country's `land_forcelimit` (or `naval_forcelimit`) modifier sum × (1 + the matching `_modifier`), floored to a whole number, at least 1.

**Starting army (`FUN_1403771b0`).** The game counts in thousandths:
- **Regiments:** n = `STARTING_ARMY_SIZE` (0.75, or `STARTING_ARMY_SIZE_AT_WAR` 1.0 at war) × the land force limit.
  - Rebel threat adds `STARTING_ARMY_SIZE_REBEL_THREAT`; a game setting can cut a percentage.
  - n is at least 1 and at most the force limit.
- **Cavalry:** the first floor(n × infantry cost / (infantry cost + cavalry cost)), which is 2/7 at base costs.
- **Artillery:** the next tenth, but only where artillery is unlocked (none in 1444).
- **Infantry:** the rest.
- **Placement:** regiments are placed round the country's provinces in turn.

**Starting fleet (`FUN_1402e8ed0`).**
- **Ships:** `STARTING_FLEET_SIZE` (0.9) × the naval force limit, at most the limit.
- **Transports:** `TRANSPORT_FRACTION` (0.5) of the ships are reserved for them, at most half the land force limit and at most 30.
- **Heavy and light:** `BIGSHIP_FRACTION` (0.4) of the rest are heavy ships and the remainder light ships.
- **Galleys:** apply when `GALLEY_INLAND_SEA_COAST_RATIO` (0.75) of the ports lie on inland seas. The heavy share and half the light ships become galleys; from 50 ships, half the galleys turn back into heavy ships.
- **Small navies:** a navy under 20 ships of a country with under 10 ports takes light ships in place of heavy ones.
- **Raising order:** galleys first, then heavy, then light; transports fill the rest.
- **Trade-post governments (`FUN_14037efe0`):** in a galley navy, half the light ships become galleys, except where a reform has `can_use_trade_post` (a Res Publica `conditional`). Those countries keep every light ship: Venice, Genoa, Ragusa, the Hansa and the plutocracies, 23 of 23 in the save.
- **Missing types:** each slot picks its type first and is raised only if the country has that unit. Natives without warships keep just their transports (2–3 each in the save).
- **Subjects:** the `subject_nation` static modifier's `naval_forcelimit` −6 applies, so a subject's start fleet is 5 ships smaller. Its land −3 does not fit the start armies (401 exact with it, 416 without).

Inland seas are the `inland_sea` terrain of `map/terrain.txt`: its `terrain_override` list, plus `inland_ocean` sea zones.

**Check against the 1444 save** (`MERCATOR_COUNTRY_DUMP`):
- **Fleets:** every country's fleet size and mix follow the save wherever the force limit agrees. England (6 heavy, 9 light, 18 transports), Denmark and the Ottomans are exact.
- **Subjects (2026-11-29).**
  - **The missing blocks:** `history/diplomacy` records vassals and marches as `vassal = { }` (403) and `march = { }` (8) blocks, which Mercator did not read, so no vassal or march existed. They are read now.
  - **The quotes:** `subject_type` values lose their quotes, so the sprites, the titles and the vassal count for `vassal_subject` match.
  - **Type modifiers:** each subject type's `modifier_subject` static modifiers (with `copy_from` and `clear`; blocks with a trigger left out) go into the subject's country modifiers, replacing the earlier blanket `subject_nation` naval −6. Vassals, marches, unions and daimyo get `subject_nation`, appanages get `appanage_subject` and `subject_tax_modifier`, and tributaries get only conditional ones.
  - **Against the save:**

    | Exact matches | Before | After |
    |---|---|---|
    | Land upkeep | 456 | 553 |
    | Infantry | 473 | 569 |
    | Cavalry | 549 | 626 |
    | Fleet sizes | 589 | 626 |
    | Prestige | 4 | 12 |
  - **Tax (`tax` column) against the save's `lastmonthincometable`:** median error 3.8% for vassals and 4.3% for independent countries, so `subject_nation`'s −6 tax income fits vassals.
- **Development force limits and autonomy (2026-11-29).** The static `development` modifier's `land_forcelimit` / `naval_forcelimit` (0.1 a point) are "affected by autonomy". Each province now adds development × (1 − its autonomy), with a capital at 0. Against the save: land upkeep exact 570 (564), fleet sizes 640 (631), naval upkeep 51 (52).
- **Generic national ideas (2026-11-29).** Mercator only read national ideas whose trigger is one tag. A country without its own now takes the first `free = yes` group whose trigger holds at the start (`zz_group_ideas.txt`: culture or technology groups), else `default_ideas`, and gains its traditions.
  - **Against the save:**

    | Measure | Before | After |
    |---|---|---|
    | Land upkeep exact | 553 | 564 |
    | Fleet sizes exact | 626 | 631 |
    | Naval upkeep exact | 49 | 52 |
    | Missionaries exact | 655 | 659 |
    | Diplomats exact | 622 | 624 |
    | Forts exact | 141 | 143 |
    | Independent tax, median error | 3.8% | 3.5% |
    | Independent tax, within 1% | 57 | 77 |

  - **Worse:** vassals' tax (3.8% → 4.3%) and tributaries' (3.5% → 3.7%).
- **Imperial free cities (2026-11-29).** A country whose capital has history `hre = yes` and whose reform has `free_city = yes` gets `free_city_in_hre` (`global_tax_income` +3). The free cities' tax now matches the save (Rothenburg, Ulm, Regensburg, Aachen and others were +3 a year short), and the independent countries' median tax error falls from 4.3% to 4.1%.
  - **The emperor** is read from `history/diplomacy/hre.txt` (Austria at 1444.11.11). Its `states_in_hre` / `free_cities_in_hre` bonuses are not applied: with them Austria's force limit would be 63 and its starting army 47 regiments, against 18 in the save, so EU4 does not count them when raising start armies.
- **Local autonomy (2026-11-29).** Province history's `add_local_autonomy` (186 provinces) is now applied as the static `local_autonomy_multiplicative`: tax, production, manpower and sailors × (1 − autonomy).
  - **Median tax error against the save:**

    | Countries | Before | After |
    |---|---|---|
    | Independent | 4.1% | 3.8% |
    | Personal unions | 5.3% | 5.0% |
    | Appanages | 2.9% | 5.0% |
    | Tributaries | 2.8% | 3.5% |
  - **More autonomy in the save:** many provinces have extra points (2–7) on top of history, and some have 100. Those sources are not traced.
  - **Territories are not the explanation.** The save's `map_area_data` lists each area's country states. Of the 140 provinces at 90+ autonomy, 125 lie in their owner's states and all are its cores (Aragon's Sardinian provinces, Lithuania's Yedisan). Most provinces outside states have low autonomy, so `territory_*`'s `min_local_autonomy` 90 does not act at the start. Also ruled out:
  - estate "guaranteed autonomy" modifiers: 132 of the 140 have none;
  - a recent owner change in history: 137 of the 140 have none since 1414.

  Many of the 100s are native lands (South America), whose tax in the save is higher than Mercator's, so that autonomy does not reduce their tax the usual way. The source of the 100s and of the extra 2–7 points is still open.
  - **Province tax formula (`FUN_140a10480`, behind `PROV_TAX_DESCR`):** yearly tax = (base tax + the capital term + flat local tax, modifier 0x17) × max(0, 1 + local and owner tax modifiers, 0x19 / 0x1a) × (1 + autonomy × the `local_autonomy_multiplicative` modifier's `local_tax_modifier`). That modifier is −1.0, so the last factor is × (1 − autonomy), as Mercator applies it.
    - **Autonomy used:** the province's, kept between the minimum at offset 0x428 and the maximum at offset 0x2df4.
    - **Monthly:** × 0.083.
    - **Capitals:** a capital's autonomy is held at `CAPITAL_MAX_AUTONOMY` (0). Applied in Mercator, this brings the appanages' median tax error from 5.0% to 2.4% (Bourbonnais 1.521 against 1.520).
    - **The capital term is tribal development.** The object at country offset 0x9a78 is the tribal development object: its callers use `TRIBAL_DEVELOPMENT_VALUE`. The whole part of its value (field 0x1c) is added to the capital's base tax.
      - **In the save:** 92 countries with `native_basic_reform` are exactly +1 a year above Mercator, consistent with a starting value of 1. Another 23 natives, 18 of them with `native_oral_tradition_reform`, are −0.1 instead.
      - **Not applied:** the starting value is in neither the defines nor the save, and the exception is unexplained. Applying +1 would be a fitted constant and would worsen those 23.
    - **Where the gaps come from:** the start-date autonomy values (Armagnac 29 / 39 in the save against 25 in history) and other modifiers, not the formula.
  - **Natives:** North American natives are still +1.3 a year high in the save.

- **The 100% autonomy of American natives (2026-11-30) is a property of this save, not a start rule.** 113 of the 132 provinces at 100% autonomy had a different owner on 1444.11.11 in the save's province history (Tumbes: colonial nation C03 on 1444.11.11, Chimú again on 1444.11.12); of the 2,340 others only one had such a change. A change of owner sets autonomy high, so those countries' force limits, start armies and transports in the save are lower than at the true start. Mercator keeps the history's autonomy. Chimú's average autonomy in the save is 80: four provinces at 100 and the capital counted at 0, which confirms the capital rule.
- **Province force limit terms (2026-11-29):** force limits now add each owned province's own terms. These are the trade good's `province` block (grain: land +0.5; naval supplies: naval +0.5, counted in every owned province, not only ports) and buildings / province modifiers (`land_forcelimit`, `naval_forcelimit`).
  - **Against the save:** land upkeep exact for 447 countries (416 before), infantry 464 (450), cavalry 542 (533), fleet sizes 577 (566), naval upkeep 46 (36).
  - **Sweden** now matches exactly.
- **Exact counts:** fleet sizes for 566 of 665 countries before the province terms (532 before the two rules above), army sizes for 301, and cavalry for 533.
- **Fleet upkeep per ship, still open:** with the ship mix now matching, differences between countries in the save give, per ship at technology 3, about 0.466 a month for a heavy ship (early carrack), 0.046 for a light ship (barque) and 0.041 for a transport (cog). The traced costs give 0.442, 0.053 and 0.042. The earlier exact upkeep matches for galley navies came from the wrong mix (46 exact before, 36 now). What makes the cost differ by unit type is not found yet.
- **Unit cost, read again (2026-11-30)** with the modifier table: the multiplier is 1 + the type's cost modifier (`infantry_cost` … `heavy_ship_cost`, `light_ship_cost`, `galley_cost`, `transport_cost`; table at `0x141c571d0`) + `global_regiment_cost` / `global_ship_cost` + the province's `local_regiment_cost` / `local_ship_cost` (building only) + `special_unit_cost_modifier` for special units, at least 0.2. Ships over the naval force limit cost ships ÷ limit times more (`BUILD_COST_NAVAL_OVERFORCELIMIT`); no country in the 1444 dump is over its limit.
- **Fleet upkeep, read again (2026-11-30):** `FUN_1403c6010` = unit cost (`FUN_140348330`; base `HEAVY_SHIP_COST` 50, `LIGHT_SHIP_COST` 20, `GALLEY_COST` 10, `TRANSPORT_COST` 12, from `FUN_140adbbf0`) × the type's `*_MAINT_FACTOR` / 12 × (1 + a cached country value at offset 0x5c, not identified) × (1 + `NAVAL_TECH_MAINTENANCE_IMPACT` 0.02 × the level in one technology tree) × (1 + `naval_maintenance_modifier` (0x3b), the country's plus the unit type's own list from `FUN_140ae7600`).
  - **Per ship from the save** (navies of barques and cogs only, solved from countries with different mixes): at diplomatic technology 3 a cog costs 0.041 and a barque 0.046 a month; at technology 2, 0.037 and 0.041. The step from 2 to 3 is about 10%, matching diplomatic technology 3's `naval_maintenance` +0.1 rather than 2%.
  - Applying that +10% alone makes the fit worse (median error 9.7% → 17%), so a negative term must offset it, plausibly the field at 0x5c. With it unidentified, nothing is changed, and fitting a constant would not be honest.
  - **Not the maintenance slider:** the 5 navies with the save's `naval_maintenance` slider at 1.0 match Mercator and the 275 at 0.0 run 0.81–0.93, but the slider-1.0 navies are the heavy-ship ones, so this is confounded. Land upkeep settles it: 645 countries with the land slider at 0.0 match Mercator's full cost (median 0.997), so the save's expense table does not reflect the sliders. The per-type gap for light ships and transports stays open.
- **Where naval upkeep misses, by fleet:** heavy-ship navies match (median ratio 1.01). Transport-only navies are native nations whose start fleet differs: CHM has 3 war canoes (a transport type) in the save against Mercator's 4 transports, and the save's per-ship cost is 0.036 against 0.041. Light-ship navies run about 10% high (Hawaii: same ships, 0.521 against 0.632).
- **The rest:** these come from Mercator's force limits. Many are one or two regiments high, and France is two low (31 against at least 34). The force-limit inputs, development and autonomy among them, are not settled.

## War score (partly traced)

**Province war-score cost (`FUN_140a19330`).** The tooltip lines (`WARSCORE_COST_*`) follow the code's order. The cost:
- starts at 5 (`WARSCORE_COST_BASE`, the tooltip's first line) plus development, capped at `AE_PROVINCE_CAP` (30);
- × `PEACE_COST_DEMAND_CAPITAL_MULT` (1.2) for the owner's capital;
- adds the province's trade power ÷ 5 (`WARSCORE_COST_TRADE_POWER`);
- adds 20% of the cost per building (the game counts buildings with a flag at offset 0x6b, not identified);
- adds `GREAT_PROJECT_WARSCORE_COST_MODIFIER` (33%) per great project;
- loses autonomy × `AUTONOMY_WARSCORE_COST_MODIFIER` (0.33);
- loses 75% for a colony.

Every province of one owner is then scaled by the same factor: 0.1, or (4 − 3 × a ratio) × 0.1 for owners with fewer than 10 of something at offset 0x1fd4.

**War score is a share, so the scaling cancels.**
- `FUN_140a192c0`: a province's war score % = its cost ÷ a total × 100.
- `FUN_14036ed30`: occupation war score = the cost of the provinces held by the enemy ÷ the cost of all the owner's provinces × 100. It only counts provinces whose field at offset 0x560 matches the capital's; that field is not identified.
- `FUN_1403747b0`: sums the same costs, counting non-cores at half.

**Mercator.** `eu4_preview_war.hpp` implements these, and the province view's `warscore_value` shows the share in percent (Ulm, one province, 100%). It counts every owned province and every building, and has no great projects or autonomy.

**Battle war score (`FUN_1401dd600`).** The function reads a battle record. A flag at offset 0x108 picks the side, and two values sit at offsets 0x64 and 0xdc.
- **With the location flag set:** this branch uses the land force limit, so it is the land form. The loser's losses ÷ (2 × the larger of its land force limit in men and those losses) × `WARSCORE_MAX_FROM_BATTLES` (40) ÷ 2. That gives at most 10 per battle.
- **Otherwise (sea battles):** 0.1 + (the loser's losses + a quarter of the winner's) ÷ 20. The flag at offset 0x108 means "the attacker won" (`FUN_140d91550`), which fixes which side is which. For land battles the record holds men; for sea battles Mercator counts ships, which is not confirmed.
- **Either way:** at least 0.1, plus the difference of two fields at offsets 0x84 and 0xfc, not identified.

**Mercator.** Each land battle adds the land form to every war the two owners fight on opposite sides (`war.battle_score`, within ±40). Naval battles add the sea form. The diplomacy page's war rows show occupation, battles and ticking; the unknown term is left out.
- **Army study:** England lost 7,084 men and France gained 1.8.
- **Army study, fought to the end:** the sea battle ends with the attacker winning, 2 ships lost against 5, worth 0.1 + (5 + 2 ÷ 4) ÷ 20 = 0.375. A land battle that ends meanwhile (4,283 men lost) is worth 1.098. Battle score rises by exactly their sum, 1.473.
- **The cost's base:** `WARSCORE_COST_BASE` 5 was added to the province cost. Paris is now 9.4% of France (10.7% without it), London 6.9% of England, and the study's occupation 8.5%.

**Ticking war score (`FUN_14075d690`, part of the monthly update).**
- **Each month:** for each war whose war goal ticks (virtual call 0x78), the side picked by virtual call 0x88 gains `DEFAULT_WARGOAL_TICKINGWARSCORE_BONUS` (0.4) × the goal's factor (virtual call 0x98). It is capped at `WARGOAL_MAX_BONUS` (25), and the other side's ticking score falls by as much, floored at 0.
- **The classes:** the war goal vtables sit in a row at 0x141d1fc68 … 0x141d207f8, 0x128 bytes apart, eleven classes. The 0x88 implementations carry these tooltips:
  - `WAR_GOAL_CONTROLLER_*` (`FUN_140d9b8e0`, `FUN_140d9f3e0`, `FUN_140da0dd0`);
  - `*_DEFEND` (`FUN_140d9f870`);
  - `*_NAVAL_SUP` (`FUN_140d9ff40`);
  - `*_SUP` (`FUN_140da09d0`);
  - the province-count version (`FUN_140da15d0`).
- **Province goals (`FUN_140d9b8e0`):** the side whose members control the war goal province ticks. Until the attacker takes it, that is the defender. Nobody ticks when a third country holds it.
- **Superiority goals (`FUN_140da09d0`):** the attacker ticks while the war's battle score (`FUN_140d91550`: the sum of the battles' `FUN_1401dd600` values, positive when the attacker won, truncated to whole points) is above `SUPERIORITY_WARGOAL_WARSCORE_THRESHOLD` (10). The defender ticks while it is below −10. So the flag at offset 0x108 of a battle record means "the attacker won".
- **Wars without a casus belli:** `common/wargoal_types` has `fallback_wargoal` (type `superiority`). Mercator gives it to wars declared without a casus belli. The attacker also loses `STABHIT_FROM_NO_CB` (2) stability (`FUN_140507200`; 1 under a condition not identified, which is not modelled).
- **War goals from a casus belli** (`preview_declare_war`, `eu4_preview_events.hpp`):
  - The casus belli is the one `declare_war_with_cb` names. Otherwise it is the first type in `common/cb_types` order that the attacker holds against the defender (`preview_has_casus_belli`) and whose `war_goal` is in `common/wargoal_types`.
  - EU4's player picks the casus belli in the declare war view and the AI picks its best; the file order stands in for both. This is an approximation.
  - The war goal's attacker side gives its `badboy_factor` and `peace_cost_factor`. They apply to the defender's provinces that its `allowed_provinces` holds, evaluated at the declaration in the province's scope with ROOT the attacker and FROM the defender. All of the defender's provinces count when there is no block.
  - A `superiority` goal ticks from the battle score. `take_capital` targets the defender's capital.
  - The other province goals target the allowed province with the most development. EU4's player chooses it, so this is an approximation.
  - Declare study: France against England gets `cb_core`/`take_core` with 7 allowed provinces. Their AE is 13.3 instead of 53.2 (× 0.25). France against Castile has no casus belli: fallback_wargoal and −2 stability.
- **The factor:** the common factor function is `mov dword [rdx], 1000`, which is 1.0. Only one class has its own factor function, which is not read yet.
- **Mercator:** `preview_tick_war_goals` (`eu4_preview_war.hpp`) runs this monthly for wars with a goal province, read from `history/wars` `war_goal = { province }`.
  - No war in `history/wars` is active at 1444.11.11.
  - Declared wars tick through their war goal's province or, for superiority goals, through the battle score. The diplomacy page's war score includes ticking.

## Peace (first step)

**At war, the diplomacy view's Declare War row becomes Offer Peace.**
- **Below 100% war score:** the enemy must accept. It judges the offer by the AI's own rule (FUN_1401bf150, the giving side: min(its enthusiasm + the offerer's war score, 101) less the demands' cost, refused outright behind untaken forts; `preview_ai_deal_acceptance_of`). A refusal changes nothing and reports the acceptance and its terms.
- **At 100%:** the demands are enforced (`preview_enforce_peace`, `eu4_preview_war.hpp`). Your side takes the enemy leader's provinces it occupies, dearest first, while their war score shares fit in 100%. Everything else either side holds goes back to its owner, and the war ends.
- **Province cost:** see "Demanding a province" below.

**Truces (`FUN_140a6fd50`).** A truce lasts (`TRUCE_YEARS` 5 + the war score taken, a whole number, × `SCALED_TRUCE_YEARS` 10 ÷ 100) × 12 + 1 months, rounded up. Mercator records one at an enforced peace and refuses a declaration of war while it lasts. In the declare study, taking all of Castile (just under 100%) gives 180 months, and declaring again is refused.

**Demanding a province (`FUN_1409a83f0` over `FUN_140a18540`).** The peace cost is not the occupation share. It is:
- the base cost (`FUN_140a19330` without the owner-wide scaling);
- less `WARSCORE_COST_ENEMY_SIZE`: the owner's total development (its overlord's for a subject, plus coalition members) ÷ 1,500, at most 33%;
- when the demander does not own the province (`FUN_140a18540`): × (1 + the demander's `province_warscore_cost` (modifier 0xbe) + `warscore_cost_vs_other_religion` (0x12f) when its religion differs from the province's + the province's `local_warscore_cost_modifier` (0x1a6, not modelled)), the tooltip's `WARSCORE_COST_MODIFIER`; then × (1 − administrative efficiency, at most 0.9: `FUN_1403fa4b0`), `WARSCORE_COST_ADM_EFF` (ported 2026-12-09);
- clamped to 1–100;
- × `PEACE_COST_DEMAND_PROVINCE` 0.8 × the war goal side's `peace_cost_factor`;
- × `WARGOAL_PEACE_FRACTION` 0.66 for the war goal province (`FUN_14099d210`).

**Left out:**
- `ALLY_PEACE_COST_MULT`, under a condition not identified;
- a second × 0.8 that `FUN_14040d2b0` gates on a list of DLCs and a country condition.

**Declare study:** with all of Castile occupied, 100% buys 7 of its 33 provinces (about 95 points, truce 174 months).

**Prestige from a peace (`FUN_1409a6e10`).**
- **Per province taken:** min(development, `AE_PROVINCE_CAP` 30) × `PO_DEMAND_PROVINCES_PRESTIGE` 0.25 × the war goal's `prestige_factor`, at most `MAX_PEACE_TREATY_PRESTIGE` (100). Mercator applies the attacker's goal factor to its allowed provinces and uses 1 elsewhere (`preview_peace_province_prestige`). The peace window's rows and total show the same value.
- **Who:** the winner gains it and the loser loses it.
- **Left out:** a ÷ 10 under a condition not identified (`FUN_1409fabe0`), and a × (1 − a country value from `FUN_1403fa4b0`).
- **Declare study:** taking 7 Castilian provinces moves the player from 5 to 26.75 and Castile from 5 to −16.75.

**Diplomatic power cost (`FUN_1409526d0`, case 0xe).**
- **The cost:** the war score demanded outside the war goal (whole points) × `PS_DEMAND_NON_WARGOAL_PEACE` 2.5 × (1 + two country modifiers, − `RIVAL_PEACE_COST_REDUCTION` 0.33 against a rival; the multiplier at least 0.01), at most `MAX_PEACE_TREATY_COST` 200. It is 0 when demanding from primitives (`PS_DEMAND_NON_WARGOAL_PEACE_PRIMITIVES`).
- **Not read anywhere in eu4.exe:** `CLAIM_PEACE_COST_DIP_FRACTION` and `CORE_PEACE_COST_DIP_FRACTION`.
- **Mercator:** charges it and refuses the peace without enough diplomatic power. Rivals, the modifiers and primitives are not separated.
- **Declare study:** 200 (the cap) for the 7 Castilian provinces.

**Economy after a peace.**
- **The split:** `compute_preview_economy` now keeps each province's owner-independent terms (local tax, raw goods, local goods size, local production efficiency, manpower, sailors). `preview_aggregate_economy` rebuilds every country's totals from the provinces it owns and controls now.
- **When it runs:** after an enforced peace and at each new month, so occupied provinces stop paying their owner tax.
- **Import is unchanged:** the country dump is byte-identical.
- **Declare study:** the player's tax goes from 8.5 to 11.17 a month after taking 7 Castilian provinces, and Castile's from 9.75 to 7.08.

**Aggressive expansion** is computed per observing country by `FUN_140385d40` (about 1,000 lines; tooltip keys `AGGRESSIVE_EXPANSION_*`). It acts through opinion and coalitions, which belong to the AI, so it is not modelled yet.

**Peace window.** At war, Offer Peace opens `peace_window` (`campaign.gui`). It is EU4's `interface/peaceview.gui` `peace_view` with that file's positions, sprites and fonts:
- the war leaders' shields, the war name and the war score;
- the Demand/Offer tabs and the seven peace-option icons;
- the sortable column headers and the province list (name, overextension, war score cost, diplomatic power, prestige);
- the summary (prestige, diplomatic power, aggressive expansion, overextension, a truce line) and the peace offer value;
- Clear Offer, Suggest Demands, Send Demand and close.

Opening it closes the management view and the army selection, as EU4's peace view does.
- **The offer is a selection:** the list shows every province of the enemy war leader, dearest first.
  - Clicking a row ticks or unticks it (`GFX_peace_list_button` frame 3 when ticked).
  - Suggest Demands ticks the dearest occupied provinces that fit in 100, and Clear Offer unticks all.
  - The summary names the cessions, and the peace offer value, prestige and diplomatic power follow the selection.
  - Send Demand enforces the selection at 100% war score, if it is worth 100 or less.
  - `PEACE_COST_DEMAND_NON_OCCUPIED_PROVINCE_MULT` has no reader in eu4.exe, so unoccupied provinces cost the same.
- **Gold:** the − / + buttons demand loans of the loser's gold. Each costs `PEACE_COST_GOLD_STEP` 5% war score, at most `PEACE_COST_GOLD_MAX` 5 loans, × 0.75 where the war goal lists `po_gold` (`fallback_wargoal`'s attacker).
  - **Loan size:** the country's loan_size (6: the byte at country offset 0x1105, set in the constructor `FUN_1402e1a30`) × estimated_loan.
  - **estimated_loan:** 0.085 × raw development in every country of the 1444 save. It is the value at offset 0xe3c that the take-loan text (`FUN_140ec4c50`) multiplies by loan_size. That link is inferred from the save's key order.
  - **Declare study:** one loan of Castile's gold is 143.31 ducats.

**Loans.**
- **Taking one:** a loan is the loan size above and adds `INFLATION_FROM_LOAN` 0.1 inflation.
- **Interest:** `BASE_INTERESTS` 4% a year + the country's `interest` modifier, at least `MINIMUM_INTERESTS` 1%, paid monthly.
- **Expiry:** after `BANK_LOAN_DURATION` 60 months a loan is repaid if the treasury covers it, otherwise extended. EU4 asks the player; the AI extends.
- **Negative treasury:** loans are taken until it is not.
- **Economy page:** shows the monthly interest and the loan amount; Take Loan, Repay Loan and Repay All Loans work.
- **Inflation:** each loan's +0.1 inflation applies the static `inflation` modifier as many times. It adds 1% a point to unit and building costs, fort and state upkeep, advisors, mercenaries and colonies. Mercator's unit costs and fort and state upkeep read those keys.
- **Declare study:** after paying a loan of gold, Castile is at −93.31. The month takes one loan (its size now smaller, as Castile lost provinces), leaving 5.63, with 0.33 a month of interest and 0.1 inflation.
- **Peace map mode:** while the window is open, the map shows the player's side dark green, the ticked provinces light green, the enemy side red and everyone else grey.
- **Aggressive expansion of a demand** (`FUN_1409a72e0`, called from the peace treaty's `FUN_1409a74e0`):
  - per province: m × min(development, `AE_PROVINCE_CAP` 30) × `PO_DEMAND_PROVINCES_AE` 0.6, capped at `MAX_PEACE_TREATY_AE` 50;
  - `PO_RETURN_CORES_AE` 0.4 replaces 0.6 when a subject of the demander has a core on the province;
  - × `ALLY_AE_MULT` 1.5 for allies not fully called in (does not arise in Mercator's two-country wars);
  - m (`FUN_14099b7b0`) is the war goal's `badboy_factor` when its peace options cover the demand, `DEFENDER_AE_MULT` 0.75 for a defender when they do not, else 1. Mercator uses the attacker's war goal `badboy_factor` for its allowed provinces and 1 otherwise; `fallback_wargoal` lets only its defender demand provinces, with badboy_factor 1. The goal's `peace_cost_factor` scales the war score cost of the same provinces.
  - The peace window's summary shows the total. Declare study: 6 Castilian provinces, AE 43.8.
  - Each observer's share is now ported (`FUN_140385d40`, see "Aggressive expansion as observers take it" below).
- **Overextension of a demand** (`FUN_1409a76d0`, the province list's column): for a province the demander has no core on, min(development, 30) × `OVEREXTENSION_FACTOR` 0.8 %, × (1 − X).
  - X (`FUN_1403fa4b0`) is a cached country value plus `administrative_efficiency` (modifier 0x111), at most 0.9.
  - X is 0 for every country in the 1444 save: its `overextension_percentage` is exactly 0.8% per uncored development for all 18 overextended countries.
  - A country's own overextension (`FUN_1403cf2e0`) has no development cap and is × `OVEREXTENSION_OVERSEAS_FACTOR` 0.5 for provinces off the capital's continent. Mercator now keeps it (`preview_update_overextension`) and applies the `over_extension` static modifier in proportion. Its file values are the effects at 100% (+5 unrest, +50% stability cost, −100% foreign trade power …); the proportional scaling is not traced.
  - At the start no country is overextended in Mercator. The save's 18 overextended countries own 41 provinces that have lost the owner's core although the country history grants it and nothing removes it before 1444 (Hulunbuir: `add_core = KHA`, removed only in 1624). None of them changed owner. What removes these cores in the game's first two days is open.
  - Correction (2026-11-30): an earlier note said those 41 provinces had changed owner. Every owned province in this save has an `owner` entry dated 1444.11.11–12, so that test proved nothing; with "a different owner on those days" none qualifies.
- **Not modelled:** the Offer tab and the other options. They are drawn with "-" or a tooltip.
- **Declare study (capture `-peace`):** 7 Castilian provinces, war score 100%, offer 95%, prestige 22, diplomatic power 200, truce 174 months.

**Not modelled yet:**
- the full peace view (tabs, choosing provinces, belligerents) and other peace options (gold, subjugation, release …);
- coalitions (the AI's), and AE from other actions than peace treaties;
- EU4's rules on full annexation;

## Technology

- **Cost** (`FUN_140b6dc60`): `PS_ADVANCE_TECH` 600 × a multiplier (1000 = 1.0), at least 0.05. The multiplier is 1 plus:
  - the tree's cost modifier (`adm_tech_cost_modifier` …), `technology_cost` (modifier 0x76) and `all_power_cost` (0x96);
  - for the next level, each `expects_institution` the country has not embraced (`FUN_140b6d970`). A filter limits it to institutions that apply; Mercator counts those some country has embraced, as it does not spawn institutions;
  - `TECH_TIME_COST` 0.3 × (level year − 1444) / (1821 − 1444), the `START_DATE` and `END_DATE` years;
  - `TECH_AHEAD_OF_TIME` 0.1 per year the level's year is still ahead;
  - a spy network's bonus for a neighbour ahead in that tree, down to `SPY_NETWORK_TECH_EFFECT_MAX` −0.3. There are no spy networks in Mercator.
- **Institutions at the start:** each `common/institutions` entry's `history` trigger tested on the country's capital. In the 1444 save, a country has embraced feudalism exactly when its capital has it, and Mercator matches all 665 countries.
- **Research:** pays the power, raises the level and adds the level's modifiers. The military level is also the country's `technology_level`, which unit choice and maintenance read.
- **Declare study:** France's level 4 in each tree costs 1144 at the start: 600 × (1 + 0.007 time + 0.9 for 9 years ahead).
- **Modifier indexes:** the registration code near `0x1408db7aa` stores each modifier's index (`[rbp+0x288]`) and name token (`[rbp+0x290]`); the exe's string entries map tokens to names. That gives all 646 registered modifiers, for example 0x3b `naval_maintenance_modifier`, 0x76 `technology_cost`, 0x111 `administrative_efficiency`. The table is kept in the Ghidra work folder as `modifier_index.txt`.

## Making cores

- **Cost** (`FUN_1409526d0`, case 0x11 of the power costs): `PS_MAKE_PROVINCE_CORE` 10 × min(development, `AE_PROVINCE_CAP` 30) × (1 − administrative efficiency), × `CORE_OVERSEAS` 0.5 off the capital's continent, × (1 + `core_creation` (modifier 0x97) − `CORE_HAD_CLAIM` 0.1 with a claim, or `CORE_HAD_PERMANENT_CLAIM` 0.25). Colonial terms (`CORE_COLONY`, `CORE_SAME_REGION`) and province modifiers are not modelled.
- **Time** (`FUN_1403817b0`): `MONTHS_TO_CORE` 36 × (1 + `core_creation`), × 0.9 with a claim, between 6 and 240 months.
  - × 0.5 for a province of the primary culture, else × 0.75 for an accepted culture (`FUN_1402fc3e0`). Province offset 0x440 is its culture; the same comparison gates `development_cost_in_primary_culture`.
  - Not applied: × 0.5 for a province whose field at offset 0x460 is the country (not identified), and `FUN_1402fc3e0`'s culture-group branch.
- **In Mercator:** the province view's add-core button (EU4's `add_core_button` position) starts it; the months count down each month and a finished core lowers overextension.
- **Declare study:** after the peace, France's overextension is 69.6%; coring a 10-development province (100 adm, 36 months) brings it to 61.6% and the stability cost from 134.8 to 130.8.

## Buying development

- **Cost of one point** (`FUN_1403e9a20`, `IMP_PROV_COST_INFO`): `PS_IMPROVE_PROVINCE_BASE` 50 (+ `PS_IMPROVE_PROVINCE_MUL` 0 per earlier purchase) × (1 + `development_cost_modifier` (0x1e1) + `local_development_cost_modifier` (0x1e2) + a cached country term at offset 0x70, not identified) × clamp(1 + `development_cost` (0xc) + the province's `local_development_cost` (0xd: terrain, climate, buildings, `development_scaled`) + `development_cost_in_primary_culture` (0x25d) for the primary culture − the capital discount + `all_power_cost`, 0.1, 100).
- **`development_scaled`** (`local_development_cost` +0.03) counts `FUN_1409f9b60`'s scale: for development D, with t = D / 10, 10 × t(t−1)/2 + t × (D mod 10 + 1). So the cost rises 3% a point times the tens digit from 10 on.
- **Capital discount:** `PS_IMPROVE_PROVINCE_CAPITAL_DISCOUNT` 5% per 100 of the country's raw development (country offset 0xe1c, saved as `raw_development`), at most 50%.
- **In Mercator:** the province view's three develop buttons buy a point with administrative, diplomatic or military power.
- **Declare study:** Paris (25 development) costs 71, and a 12-development province 54 (50 × 1.09).

## Ideas

- **Every power cost** ends in `FUN_1409524d0(country, base, multiplier)`: base × max(0.1, multiplier + `all_power_cost`), whole points.
- **An idea** (`FUN_1409526d0` case 0): `PS_BUY_IDEA` 400 × (1 + `idea_cost` (modifier 0x9a)), then the step above.
- **Slots:** the highest `allowed_idea_groups` stated by the administrative levels reached (the first at level 5).
- **In Mercator** (`eu4_preview_ideas.hpp`):
  - the next open slot opens EU4's picker (`countryideaview_ideagroupunlock`, three lists by category) with the groups whose trigger holds;
  - clicking a chosen group's slot buys its next idea with that category's power; the 7th adds the group's bonus;
  - every 3 ideas taken unlock the next national idea, and all 7 add the national ambition.
  - **IDEA_TO_TECH** (FUN_1409309b0): each idea taken in a non-national group lowers its category's technology cost by
    2%.
  - **Abandoning** (FUN_1402a7f60, EU4's abandon_idea_button on a chosen group):
    - refunds ABANDON_IDEAGROUP_REFUND (10%) × PS_BUY_IDEA (400) per idea taken, in the group's power;
    - removes the group (later groups move up), its ideas, its bonus and their technology discount;
    - national ideas lock again down to one per 3 ideas still taken. The command's follow-up checks (FUN_1402a8210) are
      taken to do this.
  - EU4 buys an idea by clicking its icon; here the slot button buys the next one.
  - Declare study: abandoning Innovative Ideas with one idea refunds 40 administrative power. The −0.02 administrative
    technology cost goes, and the idea's modifier is removed. The study captures the ideas page with the button on the chosen group (-ideas-chosen).
- **Declare study** (administrative level set to 5): 18 groups listed, Innovative Ideas chosen, its first idea bought for 400 power (prestige decay 5% → 4%).

## Constructing buildings (from the script files; the build command is not traced)

- **Which:** a building is offered when the country owns the province and has reached the technology that lists it (`temple = yes` in `common/technologies`). It must not be built, under way, or made obsolete by a built building, and its `build_trigger` must hold (`has_port`, `owner = { government = native }` …; undecided counts as no). A manufactory needs the province's trade good and is the only one. A free slot is needed unless the building upgrades one (`make_obsolete`).
- **Cost and time:** the file's `cost` × (1 + `build_cost`) ducats and `time` × (1 + `build_time`) months (modifiers 6 and 8). The province's own `local_build_cost` / `local_build_time` (from its buildings and province modifiers) add to these. Manufactories take the `manufactory` building's cost, time and modifiers.
- **Finishing:** replaces what it makes obsolete and adds its local tax, production, goods, manpower and force-limit modifiers to the province's economy terms.
- **Forts:** a finished fort raises the province's fort level by its `fort_level` (fort_15th: 2), sets the garrison to 1,000 a level (`GARRISON_SIZE`), updates the map's fort table and the country's fort count, and its upkeep follows. Declare study: Paris (capital level 1) gets fort_15th: level 3, garrison 3,000, fort upkeep 6.03 → 7.04.
- **Building scripts:** a finished building runs its `on_built` block (province scope, FROM the building country), and
  the building it replaces runs `on_obsolete`. `add_development_from_building` / `remove_development_from_building`
  change the province's development, so most buildings give +1 development of their kind. on_obsolete is empty in
  vanilla, so an upgrade keeps that point. Declare study: a temple in Paris takes its development from 25 to 26.
- **Demolishing** (EU4's demolish button on a building slot, CONFIRM_BUILDING_DESTROY; the command is not traced):
  - the owner, controlling the province, removes the building at once and at no cost (inferred from the game);
  - its modifiers go, and its `on_destroyed` block runs: remove_development_from_building takes back its point.
  - Declare study: demolishing that temple takes Paris back to 25.
- **Not modelled:** forts' zone of control changes beyond the fort table, and building in someone else's province.
- **In Mercator:** a building slot of the player's province opens the build list; the slot then shows the months left.
- **Declare study:** at administrative technology 4, Paris can build only a Temple (100 ducats, 12 months). Once it is built, France's monthly tax goes from 11.95 to 12.32.

## Zone of control (traced in part, not modelled)

- **Hostile fort covering a province** (`FUN_140a275d0(province, country)`, behind the tooltip `PROVINCE_IN_HOSTILE_FORT_ZONE_OF_CONTROL`): each province keeps a list of the forts whose zone covers it (province offset 0xb8). A fort counts when its controller is at war with the country. It does not count when an owner relation (list at relation offset 0x50) links the fort's owner and the province's owner, or when the country has access to the province's owner (relation list 0x128, flag 0x121).
- **Friendly fort** (`FUN_140a273a0`): the highest-level fort in the list that the province's owner both owns and controls.
- **Movement check** (`FUN_140d45250(army, from, to)`): ignores non-land steps and some unit types. Leaving the province the army came from, or a province with a fort friendly to it, is free. Entering a province in a hostile zone is blocked unless the army steps from that zone's fort province itself, with further exceptions for the destination's own fort and controller (allies, rebels).
- **Open:** how the list at 0xb8 is built (adjacency, fort level, mothballing) and the relation test `FUN_140374a70`. The EU4 wiki was not reachable to cross-check (HTTP 427), so nothing is applied until these are traced.

## Monarch power, rulers and advisors

- **Monthly power** (`FUN_14037f5f0`): `BASE_POWER_INCREASE` 3 + the ruler's skill (the monarch object at country offset 0x1280) + the skill of the employed advisor of that category + the national focus (+2 / −1) + `country_admin_power` / `country_diplomatic_power` / `country_military_power` (modifiers 0x124–0x126, whole points). It also adds a cached country term and +1 at `current_power_projection` 50 (offset 0x227c); neither is modelled.
- **Advisor salary** (`FUN_1401ac650`): skill² × `ADVISOR_COST` 1 × (1 + `ADVISOR_COST_INCREASE_PER_YEAR` 0.005 per year since 1444) × max(0, 1 + `advisor_cost` (0x73) + `adm/dip/mil_advisor_cost` (0x144–0x146) + `same_culture_advisor_cost` (0x137) and `same_religion_advisor_cost` (0x1f0) when the advisor shares the ruler's culture or religion), × 0.5 for an advisor scripted with discount (`SCRIPTED_ADVISOR_DISCOUNT`). Mercator compares with the primary culture and state religion.
- **Advisors in Mercator:**
  - one seat per category;
  - types and their modifiers from `common/advisortypes` (the conditional `skill_scaled_modifier` blocks are not applied);
  - historical advisors from `history/advisors` join their province owner's pool from their date until their death;
  - `define_advisor` adds to the pool; hiring and dismissing are on the court page.
  - EU4's random advisor generation is not traced; France starts with its 2 historical advisors (artist and diplomat, skill 2, discounted).
- **Rulers:** the ruler, heir and consort keep birth days, so ages advance (365-day years, no leap days).
  - `define_ruler`, `define_heir`, `define_consort`: missing skills are drawn between `MONARCH_MIN_SKILL` 0 and `MONARCH_MAX_SKILL` 6 (or `max_random_*`). A claim sets legitimacy.
  - `kill_ruler` crowns the heir, with the heir's claim as legitimacy, or leaves a regency council. It costs `MONARCH_DEATH_STABILITY_PENALTY` 1 stability.
  - Also: `kill_heir`, consort removal, `change_adm`/`dip`/`mil` (0–6), and ruler personalities.
  - **Natural death and heir birth**, daily rolls (country.cpp):
    - **Ruler** (FUN_14031c890): MONARCH_DEATH (4) × an age factor × max(0.1, 1 − monarch_lifespan), out of 182500
      a day. The age factor is 1 to age 40, then 2 / 4 / 10 / 50 / 300 for 41–50 / 51–60 / 61–70 / 71–80 / 81–90,
      and 1000 above. That is about 0.8% a year young, 8% in the sixties, 40% in the seventies.
    - **Heir** (FUN_140308420): HEIR_DEATH (1) × the same factors from age 20 (none under 20), out of 91250 a day.
    - **Heir birth** (FUN_140308570), for a monarchy with heirs and no heir: BASE_HEIR_BIRTH (120) ÷ a fertility
      divisor × (1 + heir_chance), out of 182500 a day; heir_chance of 1 or more makes it certain.
      - The divisors follow the define names, because the decompiled comparisons do not read cleanly: a male ruler
        under 30 / 40 / 50 gives 2 / 4 / 10, a female ruler under 20 / 30 / 40 gives 2 / 4 / 1000, older gives none.
      - The new heir has a name from the country's monarch names, generated skills and the ruler's dynasty, and is
        born today.
      - Its claim is not found in FUN_14030d200. It is taken as the ruler's legitimacy, at most NEW_HEIR_CLAIM_MAX
        (75).
    - A death runs the existing reign change (preview_kill_ruler).
    - Only monarchs with a birth date roll.
    - Study: 10 years over the 1445 catalogue (665 countries, fixed seed) give about 160 ruler changes, 100 heirs
      born and 20 heirs lost (168 / 104 / 19 with the advisor rolls drawing from the same dice).
  - **Advisors die** (the advisor pool's monthly update FUN_1401b6650, which covers the hired ones too; FUN_1401ad370
    is the same test):
    - MINIMUM_ADVISOR_DURATION (10) years after the advisor's date (+0x2a8), each update draws (years − 10) out of
      12 × MINIMUM_ADVISOR_DURATION_CHANCE_VALUE (15) = 180.
    - A death takes the advisor from its seat (its modifiers go) or from the pool.
    - The date is the history's for historical advisors, and the day it entered the pool for scripted ones. Others
      have none and do not roll.
    - A historical advisor also dies on the history's death date.
    - The 10-year study counts many deaths (about 5,900). Historical advisors keep their history dates, often decades
      back, so they die soon after they are placed.
  - **New advisors** (advisorpool.cpp FUN_1401b69a0, the new advisor FUN_1401adfb0): monthly, and at the start, each
    category's pool plus its hired seat is topped up to advisor_pool (modifier 0x74, base_values 3). A new advisor:
    - type: the highest of a weight × random 1..2 among the category's types, ÷ 10 for a type already present.
      - The weight is the type's `chance`: factor × each modifier's factor whose conditions hold, with the capital as
        the province scope.
      - In vanilla these only exclude (factor 0): colonial governors without colonists, naval advisors without a port,
        inquisitors outside the owner's religion, primitives and colonial nations.
    - skill: 1, 2 or 3 from a country value (+0x770) not identified; taken as 1.
    - date: today, half the time 1 to 10 years earlier.
    - female: (FEMALE_ADVISOR_CHANCE 2 + 100 × female_advisor_chance) %, with Women in History.
    - culture and religion: a province of the country (the preview takes the capital); a name from the country's
      monarch names.
    - Declare study: France's pool holds 9 advisors, 3 a category.
  - **Promoting** a hired advisor (the court's promote button). The checks come from the AI's evaluation (FUN_140116b40)
    and the cost from FUN_1401ad2d0:
    - Cradle of Civilization (DLC flag 0x14233ff24, mask bit 0x800 in FUN_140cc5ba0). It is disabled in this install.
    - skill below MAXIMUM_ADVISOR_SKILL (5);
    - the advisor's culture accepted (FUN_1402fc3e0, with cultural union);
    - PROMOTE_COST_MONTHS_ADVISOR_SALARY (60) months of the current salary.
    - Skill rises by one.
    - Declare study, with the DLC on: France's artist goes from skill 2 to 3 for 120.6 ducats. It is refused without
      the DLC.
  - Not modelled: names and dynasties that a script leaves for the game to generate, and regency council skills.
- **Declare study:** kill_ruler on France crowns Louis (4/3/2) with legitimacy 95 and −1 stability. Hiring the skill-2 artist costs 2.01 a month and raises administrative power from 7 to 9 a month.

## Natural succession: ruler death, heir death, heir birth

Every country is updated once a day (FUN_1402ee280, looped over all countries by FUN_14075b0d0). That update rolls
the ruler's death (FUN_14031a2d0 -> FUN_14031c890) and runs UpdateHeir (FUN_140308570). Ported in
`src/extension/eu4_preview_rulers.hpp`.

- **Ages** are whole years between the date's year numbers (FUN_1400cfd70: hours since 5000 BC / 24 / 365), less one
  before the birthday (FUN_140a4e2d0). An unset date is 1.1.1.
- **Ruler death**: the chance per day is N / 182500, where N = MONARCH_DEATH (4) x an age factor x
  max(1 - monarch_lifespan, MONARCH_DEATH_MIN_CHANCE_MODIFIER 0.1).
  - Age factors: 40 and under 1; 41-50 2; 51-60 4; 61-70 10; 71-80 50; 81-90 300; over 90 1000.
  - Rulers with `immortal_personality` never roll.
  - A death within a year of the inauguration is rolled but not applied.
  - It applies to every government; succession follows `preview_kill_ruler`:
    - Stability drops by MONARCH_DEATH_STABILITY_PENALTY (1) (FUN_14031db30). There is no drop for
      no_stability_loss_on_monarch_death or a religious government. The extra drop for a ruler who led an army
      (MONARCH_DEATH_LEADER_STABILITY_PENALTY) does not arise: rulers never lead armies in the preview.
    - An heir of age (AGE_OF_ADULTHOOD 15, FUN_14030b0b0) is crowned (FUN_14030b170).
    - An under-age heir stays heir and is crowned on turning 15 (the code that ends the regency is not traced).
      Meanwhile:
      - with a consort, the consort rules as regent (FUN_14030bff0). It goes through CreateNewMonarch as a regent.
        SetCurrentMonarch compares the old ruler's dynasty with the heir's, so this is no dynasty change. Karma moves
        KARMA_RESTORE_ON_RULER_DEATH towards 0 (karma is not modelled). The game then sets legitimacy from a value of
        the consort's (FUN_140362c50 with the consort's vtable 0x98 value), not identified, so legitimacy is left as
        it was;
      - A consort regent with no heir left (the heir died with no replacement) takes power in the daily ruler update
        (FUN_14031a2d0, message CONSORT_REGENT_TAKEOVER): the regency ends and legitimacy changes by
        CONSORT_TAKEOVER_LEGITIMACY_HIT (-25). `has_consort_regency` is a consort's regency.
      - without a consort, a regency council rules (FUN_140324ed0).
      - FUN_14031de40, called before the council, ends royal marriages (not modelled).
    - If an heir dies during a regency and no replacement comes, a forced succession (FUN_14031c890) brings a new
      monarch.
    - With no heir, the game creates a new monarch (CreateNewMonarch FUN_14031ead0 -> FUN_140a48cb0):
      - name: a male name from monarch_names (FUN_1403146f0, draw mode 0);
      - birth: from the birth rule below;
      - skills: from the skill generator below.
      A monarchy's new monarch takes a dynasty from FUN_1402d07e0:
      - a government with maintain_dynasty (the accessor FUN_1407ad110, offset 0x150) keeps the current dynasty;
      - otherwise rand % count picks from the primary culture's dynasty_names (FUN_140793490: the culture's dynasty
        list at +0x98, in file order);
      - else from the culture group's (FUN_140793520);
      - else from a list of the country's (+0x1110, not identified; the preview leaves the dynasty empty).
      SetCurrentMonarch (FUN_1403118a0) sets legitimacy to LEGITIMACY_DYNASTY_CHANGE (20) only when the dynasty
      changed. There is no reset if the old ruler was a regent, for elective monarchies, or under a further condition
      (FUN_1407ad290) that is not identified. A regent is compared through the heir's dynasty.
    - With no heir, a monarchy may first be inherited in a personal union (below).
    - For governments with elections (has_term_election, election_on_death, or a dictatorship with tradition of 50 or
      more) and no heir, the game creates no ruler at the death: the election event (on_death_election) defines one.
      The preview lets a generated ruler stand in, since AI events are not simulated.
- **Personal-union inheritance** (FUN_14031c890, after the heir checks; `preview_inherit_union`):
  - The dying monarch's country must be able to form unions (FUN_14036e4a0). That needs a religion group with
    can_form_personal_unions (only christian in vanilla) and a government that is not a republic (FUN_1407ac230 reads
    offset 0x98, republic; an earlier reading took it for foreign_slave_rulers).
  - The country must not be a union junior or a union senior.
  - The game goes on when FUN_140318740 is 75 or more, or when some country holds a claim on the throne (relation flag
    +0x46 bit 0, which the preview does not model). FUN_140318740 is a value 0..99 hashed from the year number, the
    monarch, heir and tag ids and the player's monarch id. It cannot be reproduced, so a uniform roll stands in: a 25%
    chance.
  - The claimant (FUN_14031a040) is another monarchy that is not a union junior and has a ruling dynasty
    (FUN_14030fa50: the ruler's, or the heir's under a regency). It needs either a royal marriage with the country or
    the same ruling dynasty. The highest prestige wins, with +1000000 for a claim on the throne. It must be able to form
    unions too.
  - The claimant becomes senior of a "personal_union" subject (FUN_1404e5630). The junior takes its ruler and gets the
    subject type's static modifiers.
  - The claimant's government needs royal_marriage, read at offset 0x1b8. That offset is inferred from
    defaults_reform's order with its blocks skipped, and it fits its use here.
  - Not ported:
    - the war of succession that replaces the union for a hash of 75-79 when the claimant is at least twice as large
      by a measure at +0x1344 (FUN_140317b30);
    - the claimant list of countries with claims (FUN_140319c50);
    - a relation list (+0x50) that FUN_14031a040 skips, not identified.
  - In the 100-year study no union formed. 315 rulers died without an heir; 29 were christian monarchies; 7 passed the
    roll; none had a claimant, because royal marriages are only the history's (the AI makes new ones in EU4).
- **Personal-union juniors share the senior's ruler.** In the 1444 save, NOR and SWE carry DAN's monarch id, and FLA,
  HOL and BRB carry BUR's monarch and heir ids. All 10 unions are like this.
  - A junior has no rolls of its own: the death roll (FUN_14031c890) and UpdateHeir return early for it
    (FUN_1403d79f0 +0x118).
  - A junior whose ruler is missing takes the senior's monarch, heir (FUN_14030f530) and consort (FUN_14030f6a0).
  - CreateNewMonarch repeats each succession for every country whose union senior (+0x18f0) is this one. That makes it
    a succession for the junior too: modifiers, personalities and flags go, stability drops under the usual rule, and
    its on_actions fire. The junior's legitimacy inside CreateNewMonarch is not traced and is left unchanged.
  - The preview copies the senior's ruler, heir and consort to the juniors after each day's update.
- **Harem governments** (has_harem, accessor 0x178) have no heir births of their own.
  - Their heirs come from the scripted harem_events.1, a mean-time-to-happen event with define_heir.
  - At SELECT_HEIR_FROM_HAREM_AT_MONARCH_AGE (30) the day update fires on_select_heir_from_harem, which is empty in
    vanilla.
  - A ruler's death fires on_death_has_harem: harem_events.2 when there is no heir.
  - The preview runs these events for the player only, so AI harem countries (the Ottomans with Domination) get no
    heirs; when their ruler dies without an heir they wait in a regency. This is the general limit that AI events are
    not simulated.
- **on_actions of succession.** CreateNewMonarch fires them once the new ruler is set, and every succession goes
  through it: crowning an heir, a new monarch, a consort regent or a regency council.
  - The order is on_monarch_death, then on_regent for a regency or on_new_monarch otherwise. In the on_actions
    object these are slots 0x228, 0x238 and 0x208, mapped from the loader FUN_140946e00.
  - CreateNewHeir fires on_new_heir (0x2d8), and an heir's death fires on_heir_death (0x2b8).
  - The preview runs an on_action's effects for every country (`country_event` queues only the player's events). It
    queues the `events` whose trigger holds, and one `random_events` pick, for the player only, because AI events are
    not simulated.
  - In `random_events`, the id 0 (usually `1000 = 0`) is the weight of no event. The on_actions pulses used to drop
    it, which made pulse events too likely; that is fixed.
  - Not ported: on_weak_heir_claim (0x2e8, when the crowned heir's claim is under a threshold not identified) and
    on_death_has_harem (0x738).
- **Elections** (FUN_14031a2d0, the day update):
  - After a natural death there is an election (on_death_election, slot 0x268). It applies to:
    - has_term_election (accessor FUN_1407abf60);
    - the engine's election_on_death (offset 0xe8). No vanilla reform sets it: the reforms' election_on_death is a
      custom attribute;
    - a dictatorship (0xa0) with republican tradition of at least DICTATORSHIP_TRADITION_FOR_REPUBLIC (50). This
      branch needs the DLC flag 0x14233fed4, Res Publica's (FUN_140cc6140 sets it from the DLC mask bit 0x4).
  - Otherwise, a has_term_election government holds one (on_new_term_election, 0x258) once the last election (country
    +0xcfc) is the term in years ago. The term (FUN_14040bf10) is the government's duration plus the election_cycle
    modifier, rounded.
  - Either way the last election becomes today. In the 1444 save it is 1444.11.11, the start date, for every
    republic.
  - has_term_election comes from republic_mechanic, and duration from the last reform that sets it.
  - The election events are the player's; for AI countries the generated new ruler stands in.
  - Not ported: a DLC-gated government value that holds term elections back (FUN_1403d84e0, with a counter at
    +0x2278).
- **Birth rule** (FUN_140a48750, through FUN_140a4e120 whenever a monarch's birth is unset): the birth falls a whole
  number of years before the inauguration (for the current ruler) or before today, on the same day.
  - The age in years:
    - papacy: 45 + r % 17;
    - (republic or dictatorship, without meritocracy) or a religious government: 30 + r % 30;
    - otherwise: 18 + r % 4.
  - This matches the 1444 save, where 447 of 467 history monarchs without a birth_date were 18-21.
  - The government accessors behind it sit at offsets 0x170 papacy, 0xd0 has_meritocracy, 0x98 republic,
    0xa0 dictatorship and 0x90 religion.
- **Government attributes** are accessors at fixed offsets of the government object. The offsets follow the order of
  `defaults_reform` (offset = 0x58 + 8 x index):
  - 0xa0 dictatorship, 0xa8 is_elective, 0xb8 heir, 0xe8 election_on_death, 0xf0 monarchy, 0x178 has_harem.
  - The alignment breaks after has_harem, so later offsets are unnamed.
- **Heir death** (FUN_140308420): the chance per day is HEIR_DEATH (1) x an age factor, out of 91250. No lifespan
  modifier applies.
  - Age factors: under 20 0; 20-30 1; 31-50 2; 51-60 4; 61-70 10; 71-80 50; 81-90 300; over 90 1000.
  - When the heir dies (FUN_140309720, no harem), the game rolls rand % 100 x (1 + heir_chance), rounded. Above
    NEW_HEIR_CHANCE_THRESHOLD (66), a replacement heir is created:
    - age: rand % the dead heir's age;
    - claim: old claim x new age / old age - 1.
- **Heir birth**: the conditions are heir = yes, not elective, monarchy, no harem, no heir, and a living ruler.
  - Chance per day: BASE_HEIR_BIRTH (120) / divisor x (1 + heir_chance), out of 182500. With heir_chance of 2 or more
    the birth is certain.
  - The divisor goes by the years since the ruler's *inauguration* (save token `inauguration`, country +0x2434), not
    the ruler's age.
  - The thresholds are tested good, then ok, then bad. The good threshold is the lowest, so the divisor is 1, then 2:
    - male rulers: 2 from 30 years;
    - female rulers: 2 from 20 years.
- **A new heir** (CreateNewHeir FUN_14030d200 -> FUN_140a54670) is born today, of the ruler's dynasty.
  - **Skills** (FUN_140a4b6a0): base = MONARCH_MIN_SKILL + floor(monarch_admin/diplomatic/military_power). Below 6, it
    gains rand % (span/2 + 1) + rand % (span - span/2 + 1), where span = 6 - base. The result is clamped to 0..6.
  - **Name and sex**: a weighted draw from monarch_names (FUN_140da9880).
    - Female names (negative weights) count at |weight| x (1 + female_advisor_chance). The game reads that modifier
      here (index 0x75).
    - Without names, the game falls back to the culture's names. These are not loaded, so the name shows "-".
  - **Claim** (FUN_140a54bc0): rand % 1000 / 1000 x range, plus legitimacy / 2, clamped to 0..MAX_HEIR_CLAIM (100).
    - Without Leviathan the range is NEW_HEIR_CLAIM_MAX (75).
    - With Leviathan the range grows with age, from NEW_HEIR_CLAIM_MAX_LEVIATHAN (25) to 75 at
      NEW_HEIR_PEAK_LEGITIMACY_CHANCE_AGE (15), and the claim gains range - 25 on top.
    - Not ported: a quarter-range bonus for two unidentified country flags (0x2891, 0x2895).
- **Dynasties of rulers and heirs.**
  - The day update (FUN_1402ee280) gives a monarchy's ruler (accessor FUN_1407ac1a0, offset 0xf0 monarchy) a dynasty
    from FUN_1402d07e0 when it has none. This runs before the heir update.
  - A new heir (FUN_140a54670) takes the ruler's dynasty when there is a ruler who is not a regent and who has a
    dynasty. Otherwise it also draws from FUN_1402d07e0.
  - maintain_dynasty is set only by Ottoman, Persian, Chinese and Japanese reforms (and a few others), so ordinary
    monarchies draw from the culture.
- **Study** (100 years of daily rolls for every country from 1444; counts include the union juniors' shared
  changes): 1467 ruler changes, 1454 heir births and 75 heir deaths; 35 regencies remain at the end.
  - on_monarch_death fired 1873 times: on_new_monarch 1538 + on_regent 335.
  - Term elections fired 652 times and death elections 62 times. 31 of 32 republics hold term elections; Venice's
    term is 4 years.
  - 2 changes left a ruler without a dynasty, both with a culture without dynasty_names (the country fallback list is
    not identified).
  - All 10 union juniors still share their senior's ruler and heir at the end.
- **Check against a real game:** between the 1444 save and an 83-day-later save (France1445_02_02), the formula
  expects 2.0 natural deaths among 322 monarchs with real birth dates.
  - 10 monarchs changed, 7 of them independently: Burgundy's death also changed Brabant, Flanders and Holland.
  - All 7 were rulers aged 18-41, so these are mostly event deaths, not age rolls.
  - The 30 monarchs born 1.1.1 in the save (regency councils) never roll.

## Institutions: spawning and spread

Ported in `src/extension/eu4_preview_institutions.hpp`. A province's presence of each institution is 0..100 (province
+0xd0, in thousandths).
- **Start:** each institution's `history` trigger is tested in every owned province. Where it holds, the institution
  is present at 100 and counts as spawned (in 1444, feudalism in 1678 of 2472 owned provinces).
- **States:** every owned area starts as a state of its owner (the 1444 save's map_area_data lists one for nearly
  every country and area it owns). Areas taken later are territories, because making states is not simulated.
- **Spawning** happens at the year tick (FUN_14075e260):
  - each institution not yet spawned tries the owned provinces in a random order;
  - the first whose can_start holds and that passes rand % 100 < start_chance (FUN_140852b30) gets it at 100;
  - the on_start event fires for the province's owner (queued for the player).
  - historical_start_date only matters at the game's setup (FUN_14074c320): an institution has spawned when (the months
    from that date to the start date) / 12, truncated towards zero, is 0 or more. Its origin is then
    historical_start_province. Nothing happens on that date during play.
- **`add_institution_embracement = { which value }`** (24 script uses) adds to a province's presence, clamped to
  0..100.
- **Growth** comes from the monthly province update (FUN_1409f35c0):
  - it applies to every spawned institution below 100 in an owned province where can_embrace holds;
  - presence grows by a twelfth of the yearly speed (FUN_140a28670 clamps to 0..100).
- **The yearly speed** (FUN_140854740) is the sum of the embracement_speed modifiers whose potential (when given) and
  conditions hold.
  - Each one counts `factor`, times the province's development when `scale = yes`. A value under 0.01 is dropped.
  - The sum is multiplied by 1 + local_institution_spread (0xd1) + global_institution_spread (0xd2). With the
    owner's religion in the province, institution_spread_from_true_faith (0x10f) is added too.
  - The preview uses the country modifiers: provinces' local_institution_spread is not summed.
  - Not ported: two further sources, a list at province +0x9d0 and the Curia's cardinals_spread_institution.
- **Triggers added:**
  - `<institution> = N` (presence);
  - `is_state`, `is_island` and `is_institution_enabled`;
  - `normal_or_historical_nations` (the default game rule);
  - `any_friendly_coast_border_province`: next to the province or one sea zone away, and owned by the same owner or a
    country at positive relations. Relations are not modelled, so a match under another owner is undecided.
  - `tooltip` lines inside custom_trigger_tooltip are no longer read as conditions. They had made every
    custom_trigger_tooltip undecided.
- **Embracing** (`preview_embrace_institution`):
  - **When allowed** (FUN_1403f6340):
    - the institution has spawned (INSTI_NOT_ACTIVE);
    - at least 10% of the country's development has it at 100 (INSTI_NOT_ENOUGH_HOLD; FUN_1403f5510 counts
      development with autonomy taken off);
    - the treasury covers the cost (EMBRACE_INSTI_COST).
  - **The cost** (FUN_1403f6b50) is EMBRACE_INSTITUTION_COST (2.5) x the development (autonomy taken off) of each owned
    province still below 100.
    - It is multiplied by 1 + 0.005 x the years since the start date's year (ADVISOR_COST_INCREASE_PER_YEAR: the game
      reads that define here) and by 1 + embracement_cost.
    - It is at least 1.
  - **Effects:** embracing pays the cost, adds the institution and its `bonus` modifiers, and runs its `effect`.
  - The bonus of institutions embraced at the start is applied too (feudalism: free_leader_pool +1).
  - Who embraces is the player's choice or the AI's. **The AI** (`FUN_14009d370`, monthly from `FUN_14009c0a0` in
    the monthly update): the first spawned, unembraced institution it can embrace (treasury test off) is embraced
    when its cost C <= q x ai_will_do x last month's regular income, q = (T + s/4) / (T + s), T the treasury, s the
    shortfall; the shortfall is borrowed first (ceil(s / loan size) loans, at most half of FUN_14033eb70 less the
    loans held). Not ported: the alternative pass on net cash >= country +0x5e8 (writer not identified) and the
    `neighbors_tech_discount` trigger. The spenders also keep the next embrace's cost in reserve
    (`FUN_140181b50`; not ported). `src/extension/eu4_preview_ai_institutions.hpp`, tests in eu4_sim_tests.cpp.
  - The technology page shows the eight institutions on its banner. Each shows "E" when embraced, or the share of the
    development that holds it. Its tooltip gives what blocks embracing or the cost, and clicking embraces.
  - The technology cost's `expects_institution` penalty now counts institutions that have spawned.
  - **Study:** in 1484, Siena (a single province, fully renaissance) can embrace for the minimum of 1 ducat and gains
    development_cost -5%.
- **Study** (40 years from 1444): renaissance spawned in 1451 in province 117, next to Florence. By 1484 it is
  complete in 22 provinces and present in 288. No country embraces it in the study, so the "owner has embraced"
  speed bonus never applies.

## Opinion modifiers

Ported in `src/extension/eu4_preview_events.hpp` (`preview_add_opinion`, `preview_opinion_year_tick`).

- **Definitions** (common/opinion_modifiers, read by FUN_140948b10; the defaults come from the loader FUN_14094d020):
  - opinion (+0x50, default 0);
  - months (+0x54; `years` x 12; default -1, meaning no expiry);
  - yearly_decay (+0x58, default 0);
  - min (+0x5c, default -200) and max (+0x60, default 200);
  - max_vassal (+0x64) and max_in_other_direction (+0x68).
- **Held modifiers** sit in the holder's relation with the target. Each instance (save block `opinion`) has:
  - the definition (+0x10) and a date, the expiry (+0x18);
  - a multiplier (+0x1c) and current_opinion (+0x20);
  - delayed_decay (+0x24) and expiry_date (+0x26).
- **Adding** (FUN_14028c4f0):
  - a modifier the holder already has towards the target stacks: `opinion` is added to its value, and the later
    expiry is kept;
  - a new one starts at `opinion`;
  - the value is clamped to [min, max]. On a stacked add, max_vassal replaces max (when set) for a holder whose
    overlord (+0x18f0) is the target.
- **Decay** happens once a year, at the year tick on January 1 (FUN_14075e260 -> FUN_1402f7e90 -> YearlyDecay
  FUN_14094db70).
  - The value moves towards 0 by yearly_decay. For a negative value the amount is multiplied by
    (1 + improve_relation_modifier of the holder, plus a scoped modifier for the pair).
  - It is then clamped as above.
  - Modifiers with delayed_decay are skipped.
  - The saves agree: Korea's opinion_KOR_supported_war_for_north was 60 at the start and 58.5 (one decay of 1.5) on
    1445.2.2.
- **Effects:** `add_opinion = { who modifier }` gives the scope's opinion of `who` the modifier.
  `reverse_add_opinion` gives `who`'s opinion of the scope. `remove_opinion` and `reverse_remove_opinion` take them
  away.
- **Triggers:** `has_opinion_modifier` and `reverse_has_opinion_modifier`.
- **Expiry:** a modifier with months expires that many calendar months after it was added. One without months and
  with decay is gone once it reaches 0.
- **Not ported:**
  - the scoped pair modifier in the decay;
  - delayed_decay, which improving relations sets.

## Government reform progress

`preview_reform_progress_month` in src/extension/eu4_preview_events.hpp ports eu4.exe FUN_14040b430 (monthly).
- **Base:** GOVERNMENT_REFORM_YEARLY_BASE_PROGRESS (10) / 12 x 100 / (100 + the average local autonomy). The average
  is plain over the owned provinces (FUN_14074a260 sums each province's autonomy, between its floor and cap, into
  country +0x2038 and divides by the province count).
- **Then:** the base times (1 + reform_progress_growth), plus monthly_reform_progress, all times
  (1 + monthly_reform_progress_modifier).
- **Not counted:** the province building parts (reform_progress_growth_building, monthly_reform_progress_building;
  native buildings only in vanilla).
- **Start:** 0 (the 1444 save has none).
- **Check:** the France 1445.2.2 save, three monthly ticks later, agrees: 983 countries at 2.496-2.499 (3 x 0.833),
  100 at 1.5 (67% autonomy), 21 at 1.875 (33%), and its republics at 4.67-4.998. The preview's three months give 2.5
  for 448 countries, 1.5 for 102, 1.875 for 21 and 5.0 for 30.
- **Republican tradition:** republics start at 100 (all 85 in the 1444 save). The static modifier
  `republican_tradition` (global_unrest -2, reform_progress_growth +1 ...) is applied scaled by tradition / 100. The
  scaling is inferred from the save: every republic on the map gains twice the progress.
- `change_government_reform_progress` adds to it. The government reforms button shows it.
- **Enacting reforms:**
  - A country's reform level is the first of its government's levels (common/governments reform_levels) without
    one of its reforms; the levels filled are `reform_level`.
  - The next level costs nothing for the first level, else GOVERNMENT_REFORM_BASE_COST (100) + (levels filled - 1) x
    GOVERNMENT_REFORM_COST_INCREASE (40), with no modifier (FUN_14040b350, which counts the reforms affordable from
    progress at country +0x9a68; FUN_14040a610 sums the cost of the levels taken the same way).
  - A reform is offered when its `potential` holds and can be enacted when its `trigger` holds too.
  - The reforms button opens EU4's reform view (interface/countryreformview.gui gov_view_reform_select, its art and
    positions): the government type, upgrades available, the next cost, the progress line and Back. Each level is
    an entry like EU4's gov_view_reform_level_entry: its banner and name (common/governments, "Power Structure" ...),
    a grid of reform icons (four a row; the reform taken for a past level, the options for the next one, dimmed
    until they can be enacted) and the reform's name and effect beside it. Clicking an option enacts it and pays the
    cost. The reforms button opens the country window's government page with the view in place of the page (below
    the window's title; EU4's exact placement relative to the country window is not confirmed). It stays open after
    enacting and closes with Back or a change of page. The progress bar is
    EU4's green reform_progress texture filled to progress / the next cost.
  - Study: England at level 1 is offered enforce_privileges, quash_noble_power, grant_noble_castle_rights,
    maintain_nobles_status_quo and grant_military_command (grant_nobles_electorate and blackmail_nobility blocked).
    With 150 progress it enacts enforce_privileges: 50 left, level 2, the next costs 140.
  - **The AI's reforms** (FUN_1400a44f0, ai.cpp):
    - Every 15 days for each AI country (its id % 15 against the day), when its progress covers the next level's
      cost, it enacts the enactable reform with the highest weight.
    - The weight is the reform's `ai` factor times the factors of its `modifier` blocks that hold, capped at 300000.
      The best starts at 0, so zero weights still tie and negative ones never win.
    - Ties are drawn at random; the draw itself is not read, so a uniform pick is used.
    - Not ported: an adjustment for reforms with governing_capacity modifiers (governing capacity is not modelled),
      and centralising states once every level is filled.
    - Study: every country given 150 progress, over 15 days 627 of 665 enact one. The most common picks are
      civil_society (92), native_oral_tradition (85), martial_society (81), then the monarchies' nobility reforms.

## Governing capacity

Ported in src/extension/eu4_preview_events.hpp (`preview_governing_capacity`, `preview_governing_used`,
`preview_apply_governing_capacity`).
- **Capacity** (FUN_1403f2e10): the technologies' and modifiers' governing_capacity, times
  (1 + governing_capacity_modifier, at least 0).
- **Used** (country +0xe2c, set by FUN_1403f31d0 over the states; each province's cost from FUN_140a2e6f0 /
  FUN_140a2e0f0):
  - development x (1 + governing_cost + state_governing_cost, or territories_governing_cost for a territory,
    + the province's local_governing_cost), plus local_governing_cost_increase, at least 0;
  - the capital's state has in_capital_state (local_governing_cost -1);
  - the multiplier is held at 0.01 or more: every capital state in the France 1445 save costs 1% of its development
    (England's 286.52 = 338 - 0.99 x 52). That floor is inferred; the decompiled code clamps at 0;
  - merchant republics (a reform with the custom attribute is_merchant_republic) have
    merchant_republic_mechanics_modifier (state_governing_cost +0.25). Inferred from the names and Venice's 139.75
    (1.25 x 96 + 0.25 x 79);
  - states are the areas owned at the start (the save's map_area_data agrees for the countries checked); areas taken
    later are territories: territories_governing_cost instead of the state cost, and territory_core /
    territory_non_core (local_governing_cost -0.75).
- **Check** against the France 1445 save's used_governing_capacity: 599 of 665 countries within 2%, with England,
  Venice, Genoa, Albania and Ming exact. Most misses are South-East Asian and Indian countries (Lan Na, Ayutthaya,
  Vijayanagar ...) and Novgorod, about 25% short: Lan Na's one state costs 0.25 x its development where the rule
  gives 0.01. Their numbers fit an extra state_governing_cost of +0.25, the merchant republic value (Vijayanagar
  288.75 = 1.25 x (263 - 40) + 0.25 x 40), yet the save lists them on feudalism_reform. Their history reforms
  (mandala_reform, nayankara_reform, veche_republic, arabic_plutocracy_reform) carry no governing cost. No vanilla
  script gives governing_cost or state_governing_cost +0.25 besides merchant_republic_mechanics_modifier, and the
  save's only mod is graphical, so the source is in the engine and not traced.
- **Over capacity** (FUN_1403f33f0): used / capacity - 1 when above. over_governing_capacity_modifier is applied
  scaled by that share (stability cost +100%, administrative efficiency -50% ... at 100% over), updated monthly.
- Not modelled: trade companies, an area's state_governing_cost_increase, the AI's reform bias when over capacity.

- **DLC flags** (FUN_140cc5ba0 maps DLC names to mask bits; FUN_140cc6140 maps bits to the flag bytes): Wealth of
  Nations bit 0x2 -> 0x14233ff50, Res Publica 0x4 -> 0x14233fed4, Mandate of Heaven 0x200 -> 0x14233ff2c, Cradle of Civilization 0x800 -> 0x14233ff24, Dharma
  0x2000 -> 0x14233ff98.

## Total opinion (has_opinion)

`preview_opinion_range` in src/extension/eu4_preview_events.hpp ports eu4.exe FUN_1403d32b0 (a country's opinion of
another). Parts the preview cannot tell widen a range; `has_opinion = { who value }` (and `reverse_has_opinion`) decide
only when the whole range is on one side of `value`.
- **Religion modifiers** (each rounded to a whole number):
  - same religion: the holder's relation_with_same_religion + the other's reverse_relation_with_same_religion;
  - same group: relation_with_heretics + reverse_relation_with_heretic_religion;
  - else relation_with_heathens + reverse_relation_with_heathen_religion.
- **Religion opinions:**
  - same religion: same_religion, or republic_same_religion when the holder is a republic;
  - same group: misguided_heretic when either religion has `misguided_heretic = yes`, else different_religion_same_group;
  - different groups: different_religions_group;
  - each of these has a `_border` variant when the two border, and a `republic_` variant when the holder is a republic
    or a third condition holds (FUN_1402ffc60 on the other's religion, not identified: both values stay in the range);
  - the Mandate of Heaven (syncretic faiths) and Res Publica (dictatorships) parts are off without those DLCs.
  - secondary religions (the history's secondary_religion: Tengri countries' vajrayana): the religion opinions
    count a match through either country's secondary religion as the same religion (FUN_14036e300), and
    same_secondary_religion adds when both share one. `has_secondary_religion` and the `secondary_religion` trigger
    read it; the `secondary_religion` effect sets it (a religion or a scope word for that country's religion) and
    fires on_secondary_religion_change; `change_to_secondary_religion` makes it the state religion.
- **Culture modifiers:** relation_with_same_culture, relation_with_same_culture_group, relation_with_accepted_culture
  or relation_with_other_culture.
- **Relations:**
  - enemy and at_war when at war; in_war_together on one side of a war;
  - same_dynasty for a holder whose government has heirs and whose ruler's dynasty is the other's;
  - royal_marriage, alliance;
  - guaranteed (the list's direction is not traced, so a one-way guarantee widens the range);
  - have_core / have_claim when the holder has a core / claim on a province the other owns (the direction is inferred
    from the tooltip text "Have a Core");
  - consort_marriage_ties when either consort comes from the other;
  - the opinion modifiers held (rounded);
  - historical_friend / historical_rival from the holder's own list (+0x2148 / +0x2178, FUN_1403c4e90 / FUN_1403c4e40).
- **Border friction** (FUN_14040e770 fills it):
  - the other's friction towards the holder is the fort level (province +0x3e4 plus the capital's, FUN_140a26b90) of the
    first of its provinces next to the holder; the order is not traced, so the range spans the bordering provinces' levels;
  - x1.25 when the holder's capital borders the other, times border_friction's opinion (-1);
  - /5 for a historical friend, /1.5 for the same culture group (/1.25 more for the same culture), /1.25 for the same
    religion;
  - whole numbers (the rounding is not traced: both ways), within the modifier's min and max;
  - a country flag (+0x18f7, not identified) on either side turns it off, so 0 stays in the range.
- **Absent in the preview's world** (0): rivals (and enemy_of_my_enemy, allied_to_rival), hegemons, defenders of the
  faith, accesses, embargoes, trade power transfers, trade leagues, subsidies, support of
  independence, excommunication and invasion nations.
- **Cores and claims** (FUN_1403d32b0 → FUN_140426b40; an earlier note here took this for an AE floor, wrongly):
  - have_core × the provinces the other owns that the holder has cores on;
  - have_claim × those it has claims on;
  - with both, a third modifier (table +0xc80, taken to be have_core) × their sum.
  - All times a strength factor: 1, or, when the holder is the weaker by a cached military strength (+0x96c8), ratio −
    (1 − ratio) / 2, at least 0.05.
  - Rounded, at least −200.
  - The strength is not computed in the preview, so the range spans factors 0.05 to 1.
- **Aggressive expansion:** the aggressive_expansion opinion modifier (see "Aggressive expansion as observers take it")
  counts among the modifiers held.
- **Not ported:** a subject and its overlord (the subject relation's part, from liberty desire and the subject type):
  `has_opinion` stays undecided between them.
- **Bordering** is a country owning a province next to one the other owns, rebuilt once a day.

## Religion changes

`change_religion` (src/extension/eu4_preview_events.hpp). The religion is a key, or a scope word or tag standing for
that country's religion.
- **A country:**
  - its tolerance, missionary strength, envoys and trade efficiency and range lose the old religion's `country`
    modifiers and gain the new one's;
  - the religion and group names and the icon follow;
  - on_religion_change fires, and its effects come from the scripts.
- **A province:** its religion, label and icon change.
- **Not ported:** whatever else eu4.exe does on a conversion (not traced).

## Events (from the script files, not from eu4.exe)

Mercator reads `events/*.txt` (country events), `common/on_actions` and `common/event_modifiers`. The code is in `src/extension/eu4_preview_events.hpp`.

- **State:** country flags and timed country modifiers. A modifier's effects come from `common/event_modifiers` and last for its duration.
- **Triggers:** evaluated against the running game. A trigger the evaluator cannot decide stays undecided, and the event does not fire.
- **Effects:** handled for prestige, treasury, stability, the three powers, years of income, flags, country modifiers, chained `country_event`, `if` / `else_if` / `else` with `limit`, and `hidden_effect`. Others are skipped and counted.
- **Firing:**
  - Mean time to happen: a monthly chance of 1 / months, with each `modifier { factor }` whose trigger holds.
  - on_actions pulses (yearly to five-yearly): the `events` whose trigger holds fire, and one of `random_events` is picked by weight.
  - Approximation: all countries share one pulse phase; EU4 spreads countries across the period.
  - Every country rolls events. Mean-time-to-happen events are spread over the month: each country rolls once, on
    day (its index mod 28) + 1. An event whose trigger requires `tag = X` at its top level is skipped for every other
    country.
  - The player's events go to the event window. Every other country's go to an AI queue (`preview_queue_event`):
    on_actions, pulses, chained `country_event` and the institutions' on_start events alike.
- **AI choices** (eu4.exe; `preview_ai_event_option`, `preview_run_ai_events`):
  - **Timing:** TriggerEvent (FUN_1406f4f40) runs the immediate block. For a country no human plays, it chooses the
    option at once (FUN_1406f0180) and executes it (CSelectEventOptionCommand). The preview runs the due AI events
    daily.
  - **Which options count:** an option counts when its `trigger` holds.
  - **Weight:** its weight (FUN_1408becc0) is ai_chance's factor times each `modifier` factor whose conditions hold,
    capped at 300000. An option without ai_chance weighs 1; that default is inferred, not traced.
  - **Pick:** with T = total weight / 100 (in thousandths), each counted option in order takes
    (weight x 1000 / T) / 1000 whole percent. The first whose running sum reaches rand % 100 is chosen. With no weight,
    or when the truncated percentages fall short, the first option is chosen.
  - **Study** (one year, every country): 43 AI events ran, with 28 effects left unhandled. The most frequent were
    flavor_may.2, mercantilism_events.3 and polynesian.14. Many triggers are still undecided, so many events never
    fire.
  - **Cost:** rolling every country's events once a month costs about 1.2 s. Spread over the month, that is about
    40 ms a day.
  - The AI's harem heirs (harem_events.1), elections (events 700/701) and the other choices that depend on events now
    run. Each still depends on its triggers and effects being decidable.
- **More triggers decided** (counted as undecided during the AI study year):
  - `always`, `is_religion_enabled` and the tech levels `adm_tech`, `dip_tech`, `mil_tech`;
  - subject tests: `is_subject_of_type` (the subject's type), `is_march` and `is_colonial_nation` (the colony subject
    types);
  - `is_or_was_tag`, in both forms; tag changes are not simulated, so it tests the current tag;
  - `truce_with`, `owns_core_province`, `is_core` (country scope), `overextension_percentage`, and `fort_level`
    (province);
  - `is_religion_enabled`: a religion without a `date` is enabled from the start; a dated one (protestant, reformed,
    anglican ...) once some country or province holds it.
  - Mechanics the preview has no state for are as at the start, where none is set, so these are false:
    - native policies, cults, incidents, personal deities;
    - disasters, privateers, Curia cardinals, reformation centers, the old missions;
    - estate privileges, rivals (`is_rival`, `any_rival_country`) and completed missions, which only the player's or
      the AI's choices create.
- **Government reforms during play** (`preview_set_reforms`, `preview_add_government_reform`; 483 + 54 script uses):
  - `add_government_reform = X` replaces the country's reform in the level (common/governments reform_levels) of its
    government that lists X;
  - `remove_government_reform` takes one away;
  - the reforms' modifiers move with them, and the government attributes and custom attributes are rebuilt (heir,
    monarchy, elections, duration ...).
  - `change_government` is not ported.
  - **Effect on events:** before this, flavor_jap.57 fired every month for each independent daimyo, because its reform
    never changed. It now fires once each.
- **Study after these:** 78 AI events in a year, 36 effects unhandled.
- **More triggers:**
  - `if` / `else_if` / `else` inside triggers: an if whose limit fails holds, and the else after it then applies;
  - `has_idea` and `<idea_group> = N` (ideas taken in that group);
  - `num_of_ports`, `senior_union_with`, `province_has_center_of_trade_of_level` and `has_seat_in_parliament`;
  - false, or zero, for mechanics with no state yet (as at the start): rebels, revolutions, federations, explorers,
    conquistadors, looting.
- **Papacy** is per religion (the save's religion data `papacy_active`, written by FUN_140dbb160).
  - It is active from the start for a religion with a `papacy` block (catholic), and `set_religion_papacy_active`
    switches it.
  - `papacy_active` tests the scope's religion (in province scope, the province's own). Which religion the trigger
    reads is inferred.
- **`is_part_of_hre` (province):** the province's membership from its history at the start; HRE changes are not
  simulated.
- **Discovery at the start:** `has_discovered = <country>` (province) holds when the province history's
  `discovered_by` names the country's technology group or tag, or the country owns the province. Exploration during
  play is not simulated.
- **Province effects:** `random_neighbor_province` / `every_neighbor_province` (with a limit), `add_claim`,
  `remove_claim` and `add_permanent_claim` (permanent claims are not distinguished). `event_target:` and
  `save_event_target_as` now work from province scopes too.
- **Province scopes by id and area:** `452 = { ... }` runs its effects on the province with that history id;
  `bohemia_area = { ... }` and `<region> = { ... }` run them on every province of the area or region that passes the
  optional `limit`. Each province's owner becomes the country scope.
- **Daimyo vassals at the start:** a history `vassal = {}` whose subject has the daimyo reform starts as a
  daimyo_vassal (the 1444 save lists all 29 of Ashikaga's history vassals as daimyo_vassal dependencies; inferred from
  the save, the engine code is not traced). daimyo_vassal counts as a vassal for `is_vassal`; its overlord gets
  daimyo_subject (empty), not vassal_subject's land force limit.
- **Personal deities at the start:** every country on the map without one whose religion has deities gets one, drawn
  among the deities whose `potential` holds by their `ai_will_do` weight. Inferred from the 1444 save: each of the 71
  hindu countries on the map has a deity and no history file sets one. The draw itself is not traced.
- **Historical friends and rivals:** country history `historical_friend` / `historical_rival` (read by FUN_140949740
  into country+0x7f8 / +0x820). `historical_friend_with` / `historical_rival_with = <country>` hold when either
  country lists the other (inferred: 56 of the 68 pairs are listed on both sides; the trigger code is not traced).
- **is_month = N:** the month (January is 0) is at least N.
- **Scope words** (`root`, `from`, `this`, `prev`) are case-insensitive.
- **Estate privileges:** `has_estate_privilege` and `num_of_estate_privileges = { estate value }` read the privileges
  the country history grants (a privilege's estate is its key's prefix). Granting and revoking during play are choices
  the preview does not make.
- **primitives = yes:** the technology group has `is_primitive = yes` (common/technology.txt).
- **Also decided:** `has_parliament` (a reform with the custom attribute has_parliament), `army_size_percentage` /
  `navy_size_percentage` (regiments or ships over the force limit), `num_free_building_slots` (province slots not
  filled), `privateer_power` (0). None in the preview yet: defenders of the faith, forced conversions, incidents,
  estate-led regencies. `add_heir_claim` changes the heir's claim (0-100).
- **Trade companies** (common/trade_companies regions):
  - Joining (FUN_1403ba790 / FUN_1403ba280, tooltip TRADE_COMPANY_ADD): the owner can add a province that is not in a
    state (an area owned at the start), not in the HRE, in a trade company region, not already in a company and not
    in the capital's super-region. FUN_1409f8620 also needs Wealth of Nations or Dharma (flags 0x14233ff50 /
    0x14233ff98) and a province outside every colonial region (common/colonial_regions).
    TRADE_COMPANY_RELIGION_RESTRICTION is 0 in vanilla; the cooldown after removal
    (TRADE_COMPANY_COOLDOWN) does not arise, as provinces never leave.
  - The province view's trade_company_button (EU4's position, moved down 121 like the rest of the window, and
    GFX_tradecompany_indicators art) adds it. As in FUN_140e33a60 it shows on the player's own province only when it
    is in the company (frame 4) or can be added (frame 3), and is hidden otherwise; the study captures both.
    Another country's province shows trade_company_icon instead: frame 1 in its owner's company, frame 2 when the
    owner could add it.
  - A joined province gets in_trade_company: its local_governing_cost (+0.25) and naval_forcelimit (+0.5) are
    applied. Its province_trade_power_modifier (+1.0) is added to the province's trade power modifiers, and its
    local_institution_spread (+0.10) to the institution speed multiplier (FUN_140854740 sums modifiers 0xd1 local,
    0xd2 global and 0x10f true faith). Its local_missionary_strength (−0.2) counts in missionary strength (below).
  - `is_owned_by_trade_company`, `trade_company_region` and `num_of_trade_companies` read it.
  - Strong companies, monthly (FUN_140b3be80, per region): the region's power is the trade power of all its
    provinces; a country's company there has the power of its provinces in the company. At TRADE_COMPANY_STRONG_LIMIT
    (0.51) or more the company is strong (byte +0x41, only set with Wealth of Nations). Each company entry holds a copy
    of trade_company_strong (merchants +1); the preview gives it to the owner per strong company (inferred from the
    copy). `num_of_strong_trade_companies` counts them. The leader swap at TRADE_COMPANY_CONTROL_LIMIT (0.6, after
    0x14233f26c days) is not modelled.
  - Trade company bonus (FUN_14095e190 with FUN_140b60340): each province gets trade_company_bonus
    (trade_goods_size_modifier +1.0) times the sum, over the companies in its trade node, of the company's share of the
    node's power times its owner's trade_company_efficiency, which is the value of the last embraced institution in
    file order (feudalism 0.2 ... global_trade 1.0). Approximations: a company counts in the node of its provinces, and
    the node's power is the trade power of all provinces in the node (the game's +0xcc is not identified). A province
    flag (0x958 & 4) that skips the bonus is not identified either.
  - Investments (common/tradecompany_investments). Who can invest (FUN_140b40520, FUN_140b3fb60, FUN_140b40210):
    - Dharma is required (0x14233ff98). This install's last launch had it disabled, so the study enables it for
      its own check.
    - The investor needs a province of its trade company in the area.
    - It must not already hold this investment, or one this one upgrades into (`upgrades_to`, walked upwards), in the
      area. Lower tiers are not required first.
    - `allow` must hold, with the first province in the area the investor owns as scope (FUN_140b3f460).
    - The treasury must cover the cost.
  - Cost (FUN_140b3f580): the investment's cost, less the cost of the investor's investment of the same category in
    the area, times 1 + trade_company_investment_cost (modifier 0x154).
  - Making one replaces the same-category tier. `owner_modifier` becomes a permanent country modifier.
    `area_modifier` applies to every province of the area, `company_province_area_modifier` to the investor's company
    provinces there, and `company_region_modifier` to the whole trade company region (the confirmation text's
    groups). These are recomputed monthly. `province_trade_power_value` is added to the base trade power (inferred).
    `owner_company_region_modifier` (trade steering) is not modelled, nor terms the preview does not simulate
    (supply limit, defensiveness, sailors, minimum autonomy).
  - `num_investments_in_trade_company_region` counts the scope's owner's investments of that kind in the scope
    province's region (FUN_140d12520); `has_trade_company_investment_in_area` checks the investor in the scope's area.
  - UI: EU4 lists the investment view (trade_company_investments_view.gui, FUN_1413c6cf0) in the province view's
    state_window, in stateviews_listbox (entry 0x2fa6, FUN_141350e10). The preview's area tab now opens that window
    with the investment view: categories in file
    order, two a row, each slot with its icon, cost, built mark and upgrade arrow. A slot can be clicked when the
    player can invest. Its tooltip lists the bonuses in the confirmation text's groups. The study captures the area
    tab before and after a company warehouse.
  - The view is listed only when its predicate holds (FUN_140ad71b0, registered for 0x2fa6 by FUN_140081ab0): Dharma
    (0x14233ff98), the area's province belongs to the player, and one of the player's provinces in the area is in a trade
    company (province flag +0x958 & 4, which FUN_140b3c8e0 sets for a company's provinces when it loads). Vanilla's
    European regions (trade_company_champagne around Paris) therefore show nothing at the start.
  - The AI does not invest.
- **State view** (the province view's area tab, EU4's state_window, FUN_141350e10):
  - Name: STATE_OF, CAPITAL_STATE_OF (the owner's capital is in the area) or TERRITORY_OF, with the is_state or
    is_territory icon. EU4 has the start's states from its setup, so the paused start screen already reads
    CAPITAL_STATE_OF; the preview registers them (preview_start_states) when the player takes a country, ahead of the
    first day's setup, which leaves the simulation unchanged.
  - State income: the owner's tax and production in the area's provinces, a month (÷ 12), less the state's
    maintenance (FUN_1403f1510, for a state only). Shown cut to two decimals.
  - Governing capacity: what the area uses (FUN_14088d5c0), as preview_governing_used counts it for that area. The
    label's appended character is taken to be a colon (inferred).
  - Provinces list (state_province_entry): name, owner shield, development, religion, culture, fort level and the
    owner's core icon, unrest and devastation (below). The sort headers sort the list (core,
    name, owner, development, religion, culture, unrest, fort; again for the other direction). The devastation
    column shows devastation (below); its header does not sort.
  - Header buttons (FUN_141349f40): make_state on a territory and abandon_state on a state for any owner, enabled only
    for the player. concentrate_development and centralize_state are shown with Leviathan (FUN_1409751b0: flag
    0x14233ff48, mask bit 0x10000, which FUN_140cc5ba0 gives "Leviathan"); they are enabled by FUN_140ac3000 and, for the
    player's state, FUN_140275980, neither ported, so the preview keeps them disabled. core_all is always shown, enabled
    when the province is the player's and FUN_1403f4160 lists provinces to core (taken as the player's non-core provinces
    in the area).
  - Edicts and prosperity (FUN_141350e10, FUN_14134ddd0): with Mandate of Heaven (0x14233ff2c) on a state; a country
    term at +0x9a78 that also hides them is not identified. Without an edict the box reads NO_CURRRENT_EDICT (so spelled)
    with GFX_no_edict; view_edicts_button is enabled for the player's state. The prosperity bar is prosperity / 1000;
    the strip's frame is 4 at 100, else 3 when FUN_140abc470 holds (the owner's stability at least 1,
    NO_PROSP_NO_POSSTABI, and a province test, taken as no devastation), else 2 when prosperity is above 0 and
    FUN_140abc610 holds (a devastated province or negative stability), else 1. Prosperity and edicts are not simulated.
  - Row values (FUN_14133c150): unrest (FUN_140a07320) and devastation (+0x42c) as FUN_1414be1a0 prints them, whole
    percent towards zero, §Y0%§! / §G-N%§! / §RN%§!, in the font's own colours (vic_18's textcolors: G 44 171 50,
    R 181 61 61, Y 219 203 71, ahead of core.gfx's global block); the fort level always, 0 included; the core icon for a
    core of the player. The list is sorted by the column at +0x26e4 (default 0, core of the player; FUN_141353b40) with
    an insertion sort (FUN_1413552e0) that reverses area order on ties.
  - Make State (FUN_1403f34f0, CanMakeState):
    - The area must not already be the country's state, and the province must be the country's.
    - Every province of the area the country owns must be its core (MAKESTATE_NOT_CORE). A province counter at
      +0x3f8 that lets some provinces through is not identified.
    - The can_make_state scripted function is empty in vanilla. No cost is taken in this code.
  - Abandon State (FUN_141349f40): shown on the country's state, refused for its capital's state;
    can_abandon_state is empty in vanilla.
  - Both buttons sit at EU4's (378, 9). Study: France abandons orleans_area (governing cost 220.31 to 211.31) and
    makes it a state again (220.31); its capital state is refused.
  - The start's states are now registered on the first day (preview_start_institutions at startup). Before, every
    area counted as a territory until the first monthly tick.
  - Study: province 1112 handed to France joins its company; France's governing cost rises from 286.31 to 287.06, its trade power from 0.87 to 1.47 (x2.45 / x1.45), and feudalism's speed there drops from 6 to 0 because the institution's own modifier requires `is_owned_by_trade_company = no`. A month later the company is not strong (merchants stay 2) and the node's provinces get +0.0028 goods produced. With Dharma on, a company warehouse in jolof_area costs 201 (1% inflation) and raises the province's trade power from 1.47 to 6.37 ((0.6 + 2) x 2.45) and production efficiency by 0.25; the depot upgrade costs 201 (400 - 200) and gives 11.27; the officers' mess adds 5 land force limit, and a second one is refused.
- **New subjects from scripts:** `create_vassal`, `create_march`, `vassalize = <country>` and
  `create_subject = { subject_type subject }` make the country the scope's subject of that type (when it is on the map
  and nobody's subject), with the type's static modifiers.
- **Privileges from scripts:** `set_estate_privilege` / `remove_estate_privilege` change the privilege list; their
  influence and modifiers are only counted at the start.
- **More country triggers:** `num_of_subjects`, `num_of_allies`, `accepted_culture` (the history's), `uses_X = yes`
  (the religion's `uses_X` flag), an advisor type as a trigger (`artist = 3`: an employed one with that skill),
  `hre_size` (countries whose capital is in the Empire), `was_player` (the played country), `<religion> = N` and
  `<trade good> = N` (owned provinces), `has_discovered = <province id>` (its history discovered_by), `colonial_parent`
  (none for a country that is not a colonial nation).
- **num_of_owned_provinces_with = { value ... }:** owned provinces where the rest holds; undecided provinces count
  both ways.
- **Sieges:** `has_siege` and `sieged_by = <country>` read the preview's sieges.
- **Yet more triggers:** `num_of_royal_marriages`, `has_wartaxes` (the war_taxes modifier), `knows_country` (owns or has
  discovered the other's capital by its history discovered_by), `legitimacy_or_horde_unity` (horde unity for a steppe
  horde), `crown_land_share` (when the estates were decided), a province by id as a trigger scope (`789 = { ... }`),
  `privateer_power` (0). None yet: imperial incidents, Council of Trent positions, heirs leading armies.
  `any_province` stays undecided: scanning the map in every country's roll made the rolls 40% slower.
- **any_country / any_known_country = { ... }:** decided only for blocks that never refer to another scope (ROOT, FROM,
  PREV, THIS, event targets). Which countries satisfy such a block is the same whoever asks, so it is computed once a
  day over every country on the map and cached (a change later the same day is seen the next day). any_country then
  holds if one does; any_known_country if one the scope knows does (another country whose capital the scope owns or has
  discovered by its history discovered_by). Other blocks stay undecided. In the one-year study the undecided checks
  fall from 23,736 to 15,768 (any_country) and 47,028 to 40,248 (any_known_country); the monthly rolls cost 1.56 s.
- **Speed:** the commonest leaves (`has_dlc`, `tag`, `religion`, `has_country_flag` ...) are answered first. The
  monthly rolls test about 4 million trigger nodes; this took them from 2.0 to 1.5 s a month.
- **None in the preview yet** (decided as absent): colonies (`colony = N`), Janissaries, church aspects, hired
  mercenary companies, former colonial nations, revolutions, policies.
- **manpower_percentage:** the pool over the maximum (the pool starts full, an approximation).
- **War exhaustion** (country +0xd10, AddWarExhaustion FUN_140364cb0 / FUN_140364c20, never below 0):
  - Every country starts at 0 (the 1444 save lists none).
  - Monthly (FUN_1402f36c0): it changes by the country's `war_exhaustion` modifier, within 0 and MAX_WAR_EXHAUSTION
    (20). The static modifier `peace` (-0.1, slot +0x5a0) is counted for a country not at war; where the game attaches
    it is not traced, the name is taken at its word.
  - Battles (FUN_1402209c0, from the battle's end FUN_140237d50, both sides): each country with armies on a side
    gains 0.2 x the side's losses (land: thousands of men; naval: ships) / (its force limit / 10, whole, only when at
    least 2; land FUN_140347b60 reads land_forcelimit 0x36/0x38, naval FUN_140347dd0 naval_forcelimit 0x37/0x39).
    The units of the losses are inferred. In the army study England (force limit 40) loses 3,315 men and gains 0.17;
    France (38) loses 7,887 and gains 0.53.
  - Other sources found: a peace's terms (FUN_140501290), a stability hit at -3 turning into +3 war exhaustion
    (FUN_140598ed0), the `add_war_exhaustion` effect (FUN_1405f9bf0) and the reduce-war-exhaustion action (-2,
    WAREXHAUSTION_REDUCTION). Not ported yet.
  - Occupation (static modifier `total_occupation`, applied by FUN_140934590 while a country flag at +0x289b is set,
    read as at war; inferred): its war_exhaustion (+0.005) x the occupied percent (FUN_14036ed30). That percent is,
    over the owned provinces on the capital's continent, the share of their war score cost (FUN_140a19330) held by
    another country. Army study: England with 8.5% occupied gains 0.042 in a month (0.526 to 0.568).
  - Blockades (static modifier `total_blockaded`, FUN_140932ea0 while at war): its war_exhaustion (+0.1) x the
    blockaded share of the owned provinces' development x (1 - autonomy). A province counts when it has the
    blockade flag or is held by another country and has a port (+0x550, the sea zone it opens on; confirmed by the
    blockade code). Army study: England's occupied port adds 0.007 to the month's 0.042 from occupation (0.526 to
    0.575).
  - Naval blockades (`preview_update_blockades`, monthly; FUN_140a1c550 per sea zone): each stationary fleet in a sea
    zone that is at war with a port's controller and has ships has blockade power, its ships' `blockade`
    (common/units) x (1 + blockade_efficiency + ADMIRAL_BLOCKADE_BONUS_PER_SIEGE_PIP 0.1 per admiral siege pip)
    (FUN_140911d00).
    The zone's ports take it in turn: each needs development x DEVELOPMENT_FOR_BLOCKADE_COST (0.5) (FUN_140a1ce10),
    and one that gets all of it is blockaded. Each coastal province's port zone (+0x550) is the sea zone under its
    port position in map/positions.txt (461 of 789 ports; inferred as EU4's rule), else the adjacent sea zone whose
    unit position is nearest the port position. They are taken in the game's order (FUN_140a33570 with
    FUN_140a1c2e0): ports with a real controller first, then those with a field at +0x388 set (not identified, not
    used), then by development, smallest first. Army study: a 10-ship French fleet in port 87's zone blockades
    87, 167, 168, 235 and 4371.
  - The `war_exhaustion` static modifier (global_unrest +1, recruit speed +2%, manpower recovery -1% ... per point) is
    applied scaled by the value, updated monthly. The scaling is inferred from the modifier's purpose, not traced.
  - `add_war_exhaustion` (FUN_1405f9bf0) adds, keeping it at 0 or more.
- **Casus belli from scripts:**
  - `add_casus_belli` / `reverse_add_casus_belli = { target type months }` give the holder a casus belli of the type
    against the target, for `months` (else the type's months in common/cb_types; none: until removed);
    `remove_casus_belli` takes it away; they expire daily.
  - `has_casus_belli`: a casus belli a script granted holds. A type marked is_triggered_only (31) holds only when
    granted. Any other type holds when its `prerequisites_self` (the holder) and `prerequisites` (the holder, FROM the
    target) hold. valid_for_subject = no rules out a subject. Undecided conditions leave it undecided. This reading
    is inferred from common/cb_types.
    - New triggers for these: `core_claim = <country>` (a core or claim on a province it owns) and
      `is_neighbor_of = <country>` (a land border).
    - More triggers: `vassal_of` / `junior_union_with = <country>`, `same_continent = <country>` (its capital's
      continent), and `is_nomad` / `is_native_tribe` / `is_migratory_tribe` from the government reforms' `nomad`,
      `native_mechanic` and `allow_migration` flags (inferred from the names; not traced in eu4.exe).
    - Study: France has cb_core on England and not on Castile. cb_claim on England stays undecided because no such type exists in
      1.37 (cb_core covers claims through `core_claim`). There are 16 nomads, 122 native tribes and 139 migratory
      countries at the start, and Golden Horde has cb_horde_vs_civ on Muscovy.
  - War declarations use them (see "War goals from a casus belli").
- **Trading bonus** (FUN_14037ee90; `trading_bonus` trigger, ported as an approximation; see the end of this entry):
  - A country has the bonus in a good when its `traded` amount of the good (country +0xc8) is at least
    TRADED_FRACTION_FOR_BONUS (20%) of the world total. A country that already has it keeps it down to 75% of that,
    15%.
  - The 1445 save agrees: Ming has the bonus in goods 14 and 15 (shares 34%), Sunda in good 31 (20%), and no other
    share reaches 20%.
  - `traded` is not production: France leads good 2's production but trades 4.4% of it. How it is computed (from the
    trade nodes) is not traced, so the trigger stays undecided.
  - The world total is the good's record (0x38 bytes each) in the trade goods manager at game +0x25d0. `FUN_140d318f0` reads the same record for the price.
  - No function that touches both +0x25d0 and a country's +0xc8 writes the per-country array. Checked: `FUN_1402cbf20`, `FUN_140d08930`, `FUN_140751cd0`, `FUN_140763b70`, `FUN_14076c710`. It is filled through a pointer obtained elsewhere.
  - **Approximation (not eu4.exe's):** a country's traded amount of a good is the sum over trade nodes of its share of the node's trade power × the node's local value of the good. Implemented in `preview_trading_bonus_month`, monthly, with the 20% / 15% thresholds.
  - Against the 1445 save it gives chinaware Ming 34% (save 34%), tea Ming 40% (save 34%) and cloves Sunda 27% (save 20%). It also gives Majapahit 26% in cloves, which the save does not have.
- **Monsoons are seasonal** (FUN_14095d970, the province update). A province gets its climate.txt monsoon zone's
  static modifier (mild, normal or severe, at static-modifier slots 0x2b0, 0x2c0 and 0x2d0) only while its region's
  `monsoon` season (map/region.txt, e.g. 00.06.01 to 00.09.30) covers today.
  - This is behind Dharma's DLC flag (0x14233ff98).
  - `has_monsoon = X` tests that current monsoon.
  - This install has Dharma disabled, so it is false here.
- **Personal deities:** `change_personal_deity` sets the country's deity. Its modifiers (common/personal_deities, the
  numeric keys) replace the old deity's, and `has_personal_deity` tests it.
- **Effect scopes:**
  - `every_` / `random_country`, `_neighbor_country` (a land border) and `_known_country` (discovery is not modelled,
    so every existing country counts as known);
  - `every_` / `random_province` (every land province);
  - each with an optional limit.
- **Triggers `any_country` and `any_known_country` stay undecided.** Testing every country inside every country's
  monthly roll made the rolls about ten times slower: 8.3 s a month, enough to time out the UI tests.
- **change_government** (country.cpp FUN_14032c2b0 -> FUN_14032d4f0) is traced only in part, and not ported:
  - a country that stops being a monarchy loses its heir and consort and breaks its royal marriages;
  - legitimacy is reset;
  - republican tradition, devotion and horde unity are raised to 50 where they apply;
  - which reforms the new government gets is not established.
- **Units from events:** `infantry`, `cavalry` and `artillery = <country>` (province scope) add a full regiment of that
  country's unit of the kind in the province. It joins the country's idle army there or forms a new one.
- **`free_vassal = <country>`** ends the subject relation: the overlord's list entry and the subject type's static
  modifiers go.
- **Power projection, dynamic part.** `add_power_projection = { type amount }` adds amount x the type's `power`
  (common/powerprojection) to the country's entry of that type, kept within its min and max.
  - Entries decay by `yearly_decay` towards 0 at the year tick. That timing is inferred: opinions decay at the year
    tick.
  - The fixed part, recalculated every update (great-power rank, age, hegemony, rivals), is not ported, so the
    `power_projection` trigger stays undecided.
  - Study: 25 twice gives 50, and 49 after a year.
- **Splendor** (country +0x48, save `splendor`):
  - the country month update (FUN_1402f36c0) adds the country's monthly_splendor (base_values gives 1);
  - only with Mandate of Heaven, the DLC flag at 0x14233ff2c, which also gates the meritocracy accessor;
  - `add_splendor` adds to it.
  - EU4's log on this install shows Mandate of Heaven disabled. That fits the 1445 save, where France still has 0 three
    months in. (The Ottomans' 100 there is not explained by accrual.)
  - Spending splendor on age abilities is the player's or the AI's choice and is not ported.
- **`declare_war_with_cb = { who }`** declares war when the player is one side (`preview_declare_war`, which the
  declare-war button now uses too).
  - It is one attacker against one defender, with the named casus belli's war goal (see "War goals from a casus belli");
    allies joining is not modelled.
  - Between two AI countries it is left undone: peace between AI countries belongs to the military AI, which is
    deferred, so such a war could never end.
- **Study now:** 92 AI events a year, with 17 effects unhandled. The most common are units in provinces (infantry,
  cavalry), declare_war_with_cb, free_vassal, add_splendor and add_power_projection.
- **Event window:** EU4's `interface/eventwindow.gui` positions and sprites; the event's own picture.
  - Text: the title, the first `desc` whose trigger holds, and the options whose `trigger` holds.
  - Localisation: the `\n` line breaks become new lines, and the colour codes and icon marks are removed. `[Root.GetName]` and `[Root.GetAdjective]` are filled in; other placeholders are shown as written.
  - Approximations: EU4 sizes the background to the text; Mercator uses a fixed size, room for about eleven lines. The immediate block runs when the option is chosen, not when the event fires. Option effect tooltips are not shown yet.
- **Ten-year study (France, fixed seed):** 12 events fired, for example corruption_event.20, trade.12 and 865.

## Still to trace

- Military access and alliances, for the supply bonus.
- The per-side combat modifier (`param_1 + 0x18`, which probably includes terrain and crossing).
- The flank branch.
- Naval combat.
- The starting treasury's X for large countries (Ming).
- The AI.

## Aggressive expansion as observers take it

FUN_140385d40 gives each other country's share of a province's AE A (the peace treaty's
`preview_peace_province_ae`). The peace treaty then adds it as the opinion modifier `aggressive_expansion` (opinion −1 a
point, min −1000, yearly_decay 2) through FUN_140383ef0. Every country except the conqueror observes; the discovery
check on the observer's capital is not ported. The defines are confirmed through the defines loader's table
(DefineTable): 0x14233ded0 AE_SAME_CULTURE ... 0x14233debc AE_ATTACKER_DEVELOPMENT.

- **Relations:**
  - the conqueror's own subject: A × (1 − 0.9) (constant at 0x141c33798);
  - an ally, or a country at war on its side: A × (1 − 0.5) (FUN_140388210). A 0.33 case under a war condition is not
    identified.
- **Development:** A × (1 + min(0.5, AE_ATTACKER_DEVELOPMENT × 10 × the conqueror's raw development) − the same for the
  loser with AE_DEFENDER_DEVELOPMENT).
  - In fixed point that is 0.1 per development point, so the 0.5 cap is reached at 5 development. The define's comment
    says 1000; the code is followed.
  - The same field (0xe1c) gives the capital discount's 5% per 100, so its scale is known.
- **Primitives:** A × (1 + AE_PRIMITIVES) for a primitive observer.
- **Cores:** A × (1 − 0.33) (0x141c337ac) when the conqueror already has a core there and the observer has none.
- **Distance:** when the observer has no core there, A ÷ (1 + AE_DISTANCE_BASE × max(0, d − 50) / 100).
  - d is the shortest distance from the observer's provinces (FUN_1402d2250; 0 when it owns the province).
  - Distances are great-circle map pixels, as for state maintenance.
- **Factor f**, starting at 1:
  - +AE_SAME_CULTURE when the province's culture is the observer's, else +AE_SAME_CULTURE_GROUP for its group;
  - +AE_SAME_RELIGION when the loser's religion is the observer's, with +AE_INFIDEL_CONQUEST when the conqueror is of
    another religion group; else AE_SAME_RELIGION_GROUP (0) or AE_DIFFERENT_RELIGION (−0.5);
  - +AE_HRE_INTERNAL for an HRE province with the observer's capital in the HRE;
  - +AE_SAME_OVERLORD when the observer's overlord is the loser's. When the observer is the overlord of both the
    conqueror and the loser, f starts at 1.5.
- **Final multipliers:** × (1 + ae_impact, at least −0.9) × max(0.01, 1 − administrative efficiency), at least 0.
- **Not ported:** spy networks and the emperor's reform that blocks AE in the HRE.
- **AE decay:** the yearly opinion tick, which is not traced for this modifier.
- **Declare study:** France takes Castilian provinces worth 48.45 AE:
  - Castile −96.9 (same culture and religion, f = 2);
  - Portugal −90.7, Aragon −83.7, Navarra −77.4, England −60.0;
  - 664 observers in all.

## Province unrest

FUN_140a07320 gives the province view's value; FUN_140a075a0 is its tooltip.

- **Zero:** for an unowned province, a country in unconditional surrender (+0x2883) or a colony.
- **Otherwise the sum of:**
  - the province's local_unrest from its modifiers (+0x2de4). The preview keeps buildings' and province modifiers'
    local_unrest, with event modifiers added and removed;
  - a base value (+0x408) and named temporary unrest (+0x418). Not simulated: 0;
  - the owner's global_unrest (country modifiers +0x645c): base values, stability, war exhaustion, overextension and
    ideas, as the preview applies them;
  - unrest_catholic_provinces (modifier 0x189) in a Catholic province.
- **Static modifiers in the local part.** Inferred from common/static_modifiers; their application is not traced.
  - non_accepted_culture (+2) for a culture the owner has not accepted. A republic also gets
    non_accepted_culture_republic (−0.5).
  - The owner's tolerance of the province's religion: own, heretic (same group) or heathen (base 3 / −2 / −3).
    - When positive, as tolerance: −1 a point.
    - When negative, as intolerance: −1.25 a point, so +1.25 a point of unrest.
- **Separatism** (CProvince::GetNationalismTimeOutYears FUN_140a08700, FUN_140a08c10, FUN_140a09080):
  - It runs out YEARS_OF_NATIONALISM (30) + the owner's years_of_nationalism (modifier 0xc2) years after the owner took
    the province. local_years_of_nationalism (0xc3) is not tracked.
  - Its unrest is the nationalism static modifier's local_unrest (+0.5) per year left; FUN_140a080d0's tooltip says
    the same: "will decay by 0.5 yearly".
  - Years left are counted in calendar years (timeout year − current year).
  - There is none while the owner has a core there: the timeout checks the province's cores each time.
  - The preview starts it when a peace hands a province over. Not ported: the history's conquests before the start,
    and the timeout's other exceptions (an owner at +0x460, a colonial-region condition).
  - Declare study: a province France takes has 30 years, +15 unrest, and 16.48 in all (culture +2, tolerance −4,
    national +3.48).
- **Cultural union** (FUN_1402fc810): a country accepts its whole culture group when, with Common Sense, its
  government rank is at least CULTURAL_UNION_MIN_RANK (3), or without it, its development is at least
  CULTURAL_UNION_MIN_DEV (1000). Two government checks ahead of these (FUN_1407ae9d0, FUN_1407aea60) and a reform field
  at +0x1420 are not identified. It applies to the non-accepted-culture terms of unrest and missionary strength.
- **Autonomy changes** (commands FUN_140aa9da0 raise / FUN_140aaa250 lower; checks FUN_1403dc1c0 / FUN_1403dca00):
  - Both need the country's own province that it controls, without autonomy_increased or autonomy_decreased on it
    (AUTONOMY_ALREADY_INCED / _DECED), and a change at all.
  - Lowering: not at war, and autonomy at least DECREASE_AUTONOMY_MIN (10). It applies DECREASE_AUTONOMY_STEP (−25)
    and autonomy_decreased (local_unrest +10), and removes recent_uprising.
  - Raising: autonomy at most INCREASE_AUTONOMY_MAX (91), and not the capital (CAPITAL_MAX_AUTONOMY 0). It applies
    INCREASE_AUTONOMY_STEP (+25) and autonomy_increased (local_unrest −10).
  - The modifier lasts AUTONOMY_CHANGE_DURATION (10950 days) × (1 + autonomy_change_time, modifier 0x115)
    (FUN_1403fa650).
  - Not ported: the authority change for Inti countries, and a religious condition on raising.
  - The province view's increase and decrease buttons run these.
  - Study: Orléans (179) raised to 25 autonomy goes from −2.75 to −12.75 unrest; lowering it is then locked, and
    raising the capital is refused.
- **Not ported:** harsh treatment (it acts on rebels).
- **Regiments do not lower unrest:** in eu4.exe they feed GetMonthlyRebelSuppression (FUN_1401a3f80, army.cpp), which
  works against rebel progress: INF/CAV/ART_SUPPRESSION 0.25 a regiment, at most MAX_REBEL_SUPPRESSION 5, gathered per
  province by FUN_140314e70. Rebels are not simulated, so neither is this. The army panel's tooltip now says so.
- **Shown in:** the province view's Unrest (with its parts as tooltip), the state view's list (sp_unrest), and the
  stability page's national unrest (global_unrest).
- **Study:** French provinces at the start are at −4.0: stability +1 gives −1, and tolerance of the true faith 3
  gives −3.
- **No check against a save:** saves record only named unrest, so these values are not compared with one.

## Missionaries

- **Strength in a province** (FUN_140355d80), at most 0.99. The sum of:
  - the country's global_missionary_strength (modifier 0x28; base_values 0.02, stability ...);
  - the province's local_missionary_strength (0x29);
  - global_heretic_missionary_strength (0x92) for a religion of the same group, else
    global_heathen_missionary_strength (0x93).
- **The province's part,** from common/static_modifiers (their application is inferred):
  - development −0.001 a point;
  - non_core or territory −0.02;
  - non_accepted_culture −0.02;
  - in_trade_company −0.2.
- **Progress** (FUN_140355cd0, applied by the missionary's tick FUN_140255f10):
  - strength × 100/30 % a day × the maintenance slider (+0xedc). The preview keeps the slider full.
  - It runs while the sender controls the province, and is done at 100% or once the province has the sender's
    religion. Under rebel control it falls 5% a day (no rebels here).
  - On completion the province takes the sender's religion.
  - MISSIONARY_PROGRESS_ON_CHANCE has no reader besides the defines loader.
- **One action at a time** (FUN_140a1baf0): a missionary, coring, a culture change or a building. The preview blocks
  building and coring where a missionary works, and a missionary where those are under way.
- **Maintenance** (FUN_14034c890) is a yearly figure; its caller FUN_140fdf5b0 takes ÷ 12 × the slider a month:
  - MISSIONARY_MAINTENANCE_DEVELOPMENT_FACTOR 0.5 × min(development, 30);
  - × (MISSIONARY_MAINTENANCE_AUTONOMY_BASE 1 + 0.75 × autonomy);
  - × (1 + ADVISOR_COST_INCREASE_PER_YEAR 0.005 a year since the start);
  - here also × (1 + missionary_maintenance_cost).
- **Sending** (inferred; the send command's checks are not traced): the country's own province of another religion, a
  free missionary (`missionaries`, base 1), nothing else at work there, and strength above 0.
- **In Mercator:** the province view's religion button (EU4's religion_button) sends one. Its tooltip gives the
  strength, the monthly progress and the expected months, or the progress of a missionary at work. Progress runs
  daily; maintenance is paid monthly.
- **Study:** Granada (223) given to France has −3.4% at the start: 2.5% base, development −1.9%, non-core −2%, culture
  −2%. So it cannot be converted. With +6% strength (a study boost) it converts in 1154 days at 2.6%.

## Devastation

The province's monthly change is FUN_140a2bac0.

- **Recovery:**
  - CONTROL_DEVASTATION_IMPACT (−1) / 12 when the owner controls the province, with no siege there (+0x388) and not
    blockaded (flag 0x40);
  - PASSIVE_DEVASTATION_IMPACT (−10) / 12 for an unowned province;
  - SURRENDER_DEVASTATION_IMPACT (−3.4) / 12 under unconditional surrender (not simulated).
- **Growth:** the province's local_monthly_devastation (modifier 300) and the owner's global_monthly_devastation
  (0x1b1). These include the static modifiers occupied (+0.2), under_siege (+0.1) and blockaded (+0.25), and scorched
  earth (not simulated).
- **Forts**, in the control case: FORT_DEVASTATION_IMPACT (−10) × a fort level ÷ the country's highest (+0x2020,
  taken to be the highest among its provinces) ÷ 12.
  - The fort is the adjacent province the owner owns and controls with the highest fort level (FUN_140a273a0).
  - Without one, the code falls back to the capital under conditions on the area and a province value not identified.
    The preview uses the province's own fort then.
- **Revanchism** in the control case: REVANCHISM_DEVASTATION_IMPACT (−0.02) × the owner's revanchism ÷ 12.
- **Not ported:**
  - migratory tribes (FUN_140a2c3d0);
  - (looting adds devastation: see Looting.)
- **Range:** devastation stays within 0..100.
- **Effects:** the devastation static modifier applies in proportion (inferred, as for over_extension). At 100 it is
  goods produced −200%, manpower and sailors −200%, development cost +20%, institution spread −200% and supply −50%.
  The preview applies the goods, manpower and development cost terms.
- **Shown in:** the state view's devastation column.
- **Study:** a French province occupied for 12 months reaches 2.4 (goods produced −4.8%), and recovers to 1.4 in 12
  months back under French control without the fort term, and to 0 with it (a fort next to it).

## Revanchism

- **Gain** (CPeaceOffer::Execute_UpdateWarScoreImpact, FUN_140990770): each losing country gains the war-score cost of
  the peace options against it. These are cessions of provinces that were its cores (option types 3 and 5) and a type
  0xf option. It is kept within 0..100 (country +0xed8).
  - A per-loser factor from FUN_140d959b0 is taken as 1.
  - The preview counts the ceded cores.
- **Decay:** REVANCHISM_MONTHLY_DECAY (0.833) a month, in the monthly country update FUN_1402f2f20. That is 10 a year;
  the define's comment says "about 20 years" for all of it.
- **Uses:**
  - the `revanchism = N` trigger;
  - devastation recovery (above).
- **Effects** (FUN_140934fb0, the country's modifier slot +0x248 that REVANCHISM_IRO shows): the static modifier
  registered at static slot 0x9f0, `recovery_motivation`, × revanchism / 100.
  - recovery_motivation: global_tax_modifier +0.5, manpower_recovery_speed +0.5, global_unrest −5, interest −1,
    defensiveness +0.25, army and navy tradition +1, horde_unity +10.
  - The preview applies it monthly as the change since last month.
  - Study: France at 49.17 gets +0.246 tax modifier and −2.46 national unrest.
- **Declare study:** Castile ends the peace with 94.96.

## Looting

Looting runs in the monthly province update (FUN_1409f35c0 → FUN_1409f7a80).

- **Looters** (FUN_1409f7f40): armies in the province of countries at war with its owner, not fighting and not
  moving.
  - Each loots (FUN_1401a38f0) its regiments' strength × INF_LOOT 0.1 / CAV_LOOT 0.3 / ART_LOOT 0.05 ducats × (1 +
    loot_amount).
  - Together at most LOOTED_MAX (5) a month.
  - At most the loot left: the province's remaining share (+0x8c8) × development × LOOTED_SCALE (1) × (1 + the first
    looter's available_province_loot) (FUN_1409fcbe0).
- **Taking it** (FUN_1409fce10):
  - the share falls by loot ÷ that total;
  - devastation rises by LOOT_DEVASTATION_IMPACT (10) × the same fraction;
  - the day is kept (+0x8cc).
  - Each looting country gets its part, by capacity, as income. The owner's ledger records the loss (0x22); the
    preview does not take it from the owner's treasury.
- **Recovery:** LOOTED_DAYS (730) after the last looting, the share grows LOOTED_RECOVERY (0.1) a month, up to 1.
- **Hordes** (FUN_1409f7a80; the horde check FUN_1407ac920 is taken to be the steppe_horde reform):
  - a looting horde gains NOMAD_LOOT_TRADITION (0.01) army tradition from a province looted afresh, LOOTED_DAYS after
    its last looting;
  - it gains HORDE_UNITY_PER_LOOT (0.25) horde unity a ducat, ×5 when the country is in no war (as the code reads the
    war table; inferred).
  - No horde loots in the studies, so this is unchecked.
- There is no `looted` static modifier.
- **Province view:** the loot icon and bar's tooltip gives the ducats left (LOOT_NOT_LOOTING) and the share.
- **Study:** a Castilian army of 10 infantry and 4 cavalry (capacity 2.2) in Orléans (12 development) during a war,
  over 3 months:
  - takes 6.6 ducats;
  - leaves 45% of the loot;
  - raises devastation to 5.5.
  The 1445 save's own wars and armies loot elsewhere at the same time.

## Corruption

- **Monthly change** (the country update `FUN_1402f36c0` through `FUN_1402c61b0`): corruption (country +0xed0) gains the `yearly_corruption` modifier (index 0xb1, `FUN_1403ed730`) / 12. It is kept between 0 and 100.
- **Lagging technology** (`FUN_140937430`): when the highest and lowest of the country's three technology levels differ by more than 2, `yearly_corruption` gains (difference − 2) × `LAGGINGTECH_CORRUPTION` (0.1), at most `LAGGINGTECH_CORRUPTION_MAX` (0.5).
- **Other sources** go through modifiers Mercator already applies: `positive_stability` (−0.02 a point), `over_extension` (+0.5 at 100%), and ideas, reforms and event modifiers.
- **Its effect** (`FUN_140938b90`, country slot +0xa00) is the static modifier `corruption` × corruption / 100: `all_power_cost` +1, `min_autonomy` 50, `global_spy_defence` −0.25 and others at 100.
- **Rooting out corruption** (`FUN_1403ed920`): the static `root_out_corruption` (yearly −1) is applied × u. u is the share of the budget slider (+0xed4) that is needed: the smallest multiple of 0.01 for which 12 × corruption + the yearly corruption without it + u × (−1) ≤ 0, between 0 and the slider.
  - Monthly cost (`FUN_1403ed850`, expense 0x1b): `CORRUPTION_COST` (0.05) × the autonomy-adjusted development (+0xe20, `FUN_140338dd0`: development × (1 − autonomy / 100) over the owned provinces) × u.
  - Mercator: the economy view's root out buttons move the slider in steps of 10%. The row shows the cost, and the treasury pays it monthly. Province autonomy is the history's local autonomy; minimum autonomy is not applied.
  - Study: France at corruption 10 with the slider at 100% uses all of it. Corruption goes 10 → 9.917 for 12.55 ducats a month (adjusted development 250.9).
- **Mercator:** `preview_corruption_month` (`eu4_preview_events.hpp`). Declare study, one year: only France (overextended after the study's peace) gains corruption, 0.308.

## Army and navy maintenance sliders

- **Sliders:** country +0xe0c (army) and +0xe10 (navy), 0–1, set by the player.
- **Upkeep:** army maintenance (`FUN_14034a7f0`, expense 6) and fleet maintenance (`FUN_14034b180`) are × (0.5 + slider / 2) on the regular units' cost.
  - The maintenance modifier's multiplier (1 + `land_maintenance_modifier` / `naval_maintenance_modifier`, `FUN_1403c6650`) is at least `MIN_ARMY_MAINTENANCE` / `MIN_NAVY_MAINTENANCE` (0.1).
- **Maximum morale** (`FUN_14033fc70`, called by `FUN_14093e160` with each slider): the slider × the morale from technology and modifiers.
  - The slider is raised to 0.75 when a per-country value in a table at game +0x1d48 is 0. That table is not identified, so this is not modelled.
- **Mercator:**
  - `preview_max_morale` caps recovery, sets new units' morale and scales morale damage.
  - The economy view's army and fleet arrows move the sliders in steps of 10%.
  - The sliders' handles stay drawn at full, but the track fill follows the slider.
  - Declare study: France's army at 50% pays 5.30 instead of 7.07 a month, and its maximum land morale is 1.29 instead of 2.58.

## The AI's units and army mix (2026-12-12)

The AI never changed its units and recruited only infantry. In the observer run's saves the AI holds 36% artillery by 1600 and 40% by 1650 (countries at military technology 11+), with cavalry near 20% throughout. Upkeep per regiment was 2.46 ducats a year against Mercator's 1.78 in 1490, and 3.6 against 1.97 in 1600.

- **Which units (`FUN_1402e4690`).** For each kind, among the units the military levels have enabled whose `unit_type` is the country's (or none), the highest score wins (`FUN_140adafc0`: the six morale, fire and shock pips), +2 for the country's `historical_units` (the list at country +0xd80); the first of equals stays.
  - EU4 runs it when the unit type changes (`FUN_14032bd80`) and with technology copied from an overlord (`FUN_1403c7360`). That the AI also takes it on each military level is inferred from the saves: in the 1650 save the AI's infantry is this pick for 279 of 284 countries, cavalry 259 of 283 and artillery 274 of 279. The others are units with trigger blocks (mostly African cavalry), which the port leaves out with the ship kinds.
  - A level's new units are taken for a kind the country has none of (`FUN_140b6bcf0`), for the player too: that is how the first artillery arrives.
  - **Changing a unit (`FUN_140341fd0`):** the country's regiments and queued regiments of that kind become the new unit, morale at most `UNIT_TYPE_CHANGE_MAX_MORALE` (0.51).
- **The mix (`FUN_14016b600`).**
  - Cavalry = the cavalry share − 20 (a literal), infantry the rest.
  - With an artillery unit: artillery = `ARTILLERY_FRACTION` (0.25), doubled from `FORCE_COMPOSITION_CHANGE_TECH_LEVEL` (11). Infantry and cavalry keep their shares of the rest. Without a cavalry unit its share goes to infantry.
  - "Reduced when on tight budget": the full army at the force limit costs C = the limit × the shares' upkeep (`FUN_1403c6970` × (1 + the over-limit factor `FUN_14034b0a0`, regiments over the limit × `LAND_FORCELIMIT_EXTRA_COST_FACTOR` / the limit) × (slider / 2 + 0.5)) + 0.01. When the army post (+0x440) is below C, with t = 1 − post / C, each share is cut by t × its kind's part of the three upkeeps, and the shares are scaled back to 1.
- **The cavalry share (`FUN_14016b2b0`).**
  - r is the `cav_to_inf_ratio` modifier (index 0x12b; `base_values` 0.5). A horde (`FUN_1407ac920`, taken to be `steppe_horde`) wants min(r, `MAX_CAV_PERCENTAGE` 50%).
  - Anyone else computes y = max(100, combat width / min(r, s)) × e × 2.5 and holds it within [min(r, `MIN_CAV_PERCENTAGE` 5%), min(r, 50%)]:
    - combat width is the technology's own (+0x2440 +0x60, token `combat_width`);
    - s = 15 × (1 + the technology's `supply_limit`, +0x8c) × (1 + min(regiments, 50) / 100) (`FUN_1403ed2f0`);
    - e = (cavalry strength × infantry cost) / (cavalry cost × infantry strength), where a unit's strength is (its six pips + 40) × (1 + `infantry_power` / `cavalry_power`) (`FUN_14016b200`).
- **The kind recruited next (`FUN_14016c6d0`).** The wanted numbers are each share × the whole force limit, against the regiments of each kind fielded and queued.
  - The order: infantry under half its number; cavalry, then artillery, under half; infantry, cavalry, artillery under their numbers; then under twice. Past twice for every kind, the dice decide (`FUN_1414c71b0`, random).
  - Before that order applies: infantry while 2 or fewer, the first cavalry, infantry up to 5, then a second cavalry.
  - **Money:** a kind priced above the fund falls back. Artillery falls back to cavalry under its number, and infantry under its number is bought instead. At war, anything else falls back to infantry.
  - Mercator's AI hires no mercenaries, so the companies (`FUN_140ae3130`) are 0 and the infantry test always holds. Country +0x1c80 is not identified (taken as 0).
- **Mercator:** `preview_ai_pick_units` after each AI military level, `preview_adopt_new_units` in `preview_research_technology`, `preview_ai_force_shares` / `preview_ai_cavalry_share`, and `preview_ai_recruit_kind` in peacetime (from the land fund, under the month's army post) and wartime (from the treasury) recruiting.

## Legitimacy, horde unity and republican tradition

- **Country fields:** legitimacy is at +0x1090, read through `FUN_140362b70`. A personal-union junior reads its senior's. Horde unity uses the same field. Republican tradition is at +0x1094.
- **Monthly** (the country update `FUN_1402f36c0`, after prestige):
  - A government with horde unity (`FUN_1407ac7f0`) gains the `horde_unity` modifier (0x89) / 12 (`FUN_140362ac0`).
  - Otherwise a government with legitimacy (`FUN_1407ac1a0`):
    - as a personal-union junior (`FUN_1403d7b10`), takes its senior's legitimacy;
    - otherwise gains the `legitimacy` modifier (0x88) / 12 (`FUN_140362d50`).
  - Any other government's legitimacy is set to 0 (`FUN_140362c50`).
  - Both values are kept between 0 and 100.
- **Devotion and meritocracy** (the same monthly update):
  - A theocracy (`FUN_1407ac600`; Mercator: the reform flag `religion`) gains the `devotion` modifier (0x87) / 12 (`FUN_140362e30`, field +0x1430).
  - A meritocracy (`FUN_1407ac710`) gains the `meritocracy` modifier (0x128) / 12 (`FUN_14032a3c0`, field +0x1434).
  - Both stay between 0 and 100. Other governments are set to 0 (`FUN_140362e00` / `FUN_14032a390`).
  - Declare study: the Papal State is a theocracy at yearly devotion −0.5 (base_values) and stability 0, so it stays at 0.
- **Army and navy tradition** (same monthly update):
  - The update calls `FUN_140357360(country, FUN_140410990(...))` and `FUN_140357390(country, FUN_1404109c0(...))`, which both go through `FUN_1404103f0` with modifiers (0x56, 0x58) for the army and (0x57, 0x59) for the navy.
  - Each month: tradition += (the `army_tradition` / `navy_tradition` modifier − max(0, tradition × `army_tradition_decay` / `navy_tradition_decay`)) / 12, kept between 0 and 100 (SetArmyTradition `FUN_1403571d0`).
  - Fields: army tradition +0xe40, navy tradition +0xe44.
  - The static `army_tradition` (static slot +0x8d0) is applied × army tradition / 100 (`FUN_140933e90`).
  - Mercator now keeps navy tradition and adds the `navy_tradition` trigger and `add_navy_tradition` effect.
  - Declare study: France's army tradition goes from 13 to 12.36 in a year at decay 0.05.
- **Army professionalism** (same monthly update): + `yearly_army_professionalism` (0x132) / 12 (`FUN_140405840`), between 0 and `MAX_ARMY_PROFESSIONALISM` (1). Ported.
- **Absolutism** (same update): + `yearly_absolutism` (0x112) / 12 (`FUN_1402a0a20`, country +0x4c), between 0 and `max_absolutism` (0x113).
  - Only applies once a game flag (+0xe8 of the object at game +0x2420, `FUN_1403fa490`) is set, presumably the Age of Absolutism. A revolutionary government gains `yearly_revolutionary_zeal` (0x197) instead.
  - The flag is the current age's: +0xe8 of the age object at game +0x2420, set for ages with an `absolutism` block. Ported (`preview_absolutism_month`) with the `absolutism` trigger and `add_absolutism` effect. Revolutionary zeal is not modelled.
- **Splendor:** `monthly_splendor` (0x8b) is added only with the flag at 0x14233ff2c (Mandate of Heaven), which is disabled in this install.
- **Yearly** (`FUN_1402f7e90`, "YearlyUpdate"): a republic that is not a meritocracy or dictatorship gains the full `republican_tradition` modifier (0x8a), between 0 and 100.
  - The government tests `FUN_1407ac3e0`, `FUN_1407ac230` and `FUN_1407ac710` are read as republic and meritocracy. Mercator uses its government flags for them.
- **Legitimacy sources:**
  - The static modifier `prestige` (legitimacy +1 among others) × prestige / 100. The scaling is inferred from its file comment.
  - `num_of_marriages` (+0.1) × royal marriages. Inferred from the name.
  - `negative_stability`, `power_projection` and event modifiers through modifiers already applied.
- **Mercator:**
  - `preview_government_values_month` and `preview_republican_tradition_year` (`eu4_preview_events.hpp`).
  - A horde is a country with the steppe_horde reform, and a government with legitimacy is a monarchy.
- **Start values** (country constructor `FUN_1402e1a30`): legitimacy, devotion and meritocracy 100; republican tradition 0. Mercator now starts devotion and meritocracy at 100. The monthly update sets them to 0 for governments without them.
- **Effects of the level** (`preview_apply_level_modifiers`). The scaling comes from the static modifiers file's comments; the divisor is inferred, not traced:
  - `legitimacy`, `horde_unity`, `devotion` and `meritocracy`: × (value − 50) / 100, for the governments that have each.
  - `low_meritocracy`: × (50 − meritocracy) / 50 below 50 ("0.2 at 0 Meritocracy").
  - `army_tradition` and `navy_tradition`: × tradition / 100 (traced for the army: `FUN_140933e90`).
  - The divisor matches EU4's values at 100: legitimacy gives diplomatic reputation +1, and army tradition gives land morale +25%.
  - Study: Castile at ~100 legitimacy gains diplomatic reputation +1.0 and global unrest −2.0. Golden Horde at 98 horde unity gains discipline +4.8%.
- **Declare study, one year:**
  - 143 of 488 monarchies gain legitimacy.
  - Castile, at −16.5 prestige after the study's peace, goes from 100 to 99.83.
  - Golden Horde's horde unity goes from 100 to 98 (base −2).
  - Venice stays at 100 republican tradition.

## Ages

- **Monthly** (`FUN_140771000`, called from the monthly game update `FUN_14075d690`): while the next age's `can_start` holds (`FUN_14008bac0`, which evaluates the trigger only), the progress at game +0x2428 gains 100 / `AGE_USHER_IN_TIME` (120 months).
- **At 100:** the next age (file order of common/ages) becomes current (game +0x2420) and the progress returns to 0.
- **Start years:** the `start` years in common/ages are not tested here. They only pick the scenario's age at the start.
- **on_new_age** (on-actions +0xe48) fires for every country in the game's list (+0x1ce8) after the switch. Ported for the countries that exist. The age's other effects (objectives, abilities) are not run.
- **Forced study change:** with `can_start` cleared and progress at 99.5, the age becomes the Reformation, progress returns to 0, and on_new_age fires 665 times.
- **Mercator:** `preview_ages_month` (`eu4_preview_events.hpp`); `can_start` is evaluated with no country in scope.
- **Declare study:** 4 ages. The next age at 1444 is the Reformation, whose `can_start` (`is_religion_enabled = protestant`) is false, so progress stays 0.

## Great powers

- **Score** (`FUN_1407cf0c0` × `FUN_1407cb730`, used by the ranking `FUN_1407cdf50`):
  - the country's development (+0xe1c: `FUN_140338dd0` without the autonomy reduction) + `GREAT_POWER_SUBJECT_CONTRIBUTION` (0.5) × its subjects' development;
  - × 1.5^−n, where n is the institutions that have spawned and the country has not embraced. `FUN_141706370` / `FUN_141706490` on 1.5 are read as a logarithm and an exponential ("INSTITUTION_GREAT_POWER_BONUS").
- **Ranking:** countries that are nobody's subject (the overlord tag's valid byte +0x18f7 is 0) and own provinces. The best `NUM_OF_GREAT_POWERS` (8) are great powers.
- **Not modelled:** the leaving great powers (`LEAVING_GREAT_POWER_YEARS`, 5).
- **Mercator:** `preview_rank_great_powers` runs at the start and monthly, and the `is_great_power` trigger uses it.
- **Declare study (1444):** Ming 1556, France 407, England 338, Ottomans 320, Mamluks 313, Timurids 275, Aragon 272, Lithuania 268.

## Large debt

- **`is_in_large_debt`** (`FUN_140bc0f50`) reads the country flag +0x28a0. The monthly update `FUN_1402f2f20` sets it from `FUN_14033d390`.
- **The test:** it applies only when the last bankruptcy (+0xe00) is more than `BANKRUPTCY_DURATION` years ago. Then:
  - with loans (+0xdf8) and a negative monthly balance (`FUN_1402f0f60`, "IN_DEBT_LOANS_DEFICIT"), the country is in large debt;
  - otherwise it is when its loans add up to more than 60 × the sum of its income terms (+0x770 per category, with several categories left out). The tooltip is "IN_DEBT_YEARS", so this is read as 5 years of monthly income.
- **Mercator:**
  - Bankruptcy is not modelled.
  - The income terms are taxation, production and trade.
  - The balance is that income less land and naval upkeep and interest.

## The Curia's cardinals

- **Start** (`FUN_140db6c40`): `MIN_CARDINALS` (7) + the years since the scenario start, at most `MAX_CARDINALS` (49). They are chosen by `FUN_140a47e10` among the provinces of the Papacy's religion whose owner shares it and that have no cardinal.
- **Weight** (`FUN_140dbc840`), for a province of development at least `MINIMUM_DEVELOPMENT_ALLOWED` (10):
  - unity × (1 + owner development / `COUNTRY_DEVELOPMENT_DIVIDER` 200) × development / (1 + 0.5 × the owner's cardinals);
  - the 0.5 is a float at 0x141d99d94, and the owner's cardinals are counted by `FUN_140db8030`;
  - unity is the owner's religious unity (+0xee0 + the `religious_unity` modifier, between 0 and 1), or 1 with `no_religion_penalty`.
- **Yearly addition** (`FUN_140db6a70`, from the yearly Papacy update `FUN_140db5a40`): while there are fewer than `MAX_CARDINALS` (49), one is added, picked uniformly from the `NUMBER_OF_POSSIBLE_CARDINALS` (10) best weights. The first random draw picks the province; the weighted walk after it only ends the loop.
- **Removal** (`FUN_140db5bf0`): a cardinal is removed when its province or the owner leaves the Papacy's religion, or when the owner holds more than `MAX_CARDINALS_PER_COUNTRY` (7). Cardinals have no age (`FUN_140a46f30` stores only the province).
- **How often the removal runs** is not traced; Mercator runs it yearly with the addition (`preview_cardinals_year`).
- **Declare study, ten years:** 17 cardinals across 14 countries.
- **Approximations in Mercator** (`preview_start_cardinals`):
  - religious unity is the share of the owner's development in its state religion;
  - eu4.exe keeps a running top list over provinces in order, while Mercator takes the best weight one at a time.
- **`num_of_cardinals`** counts the cardinals in the country's provinces.
- **Declare study:** France 183, England 174 and 236, Venice 112, LAN 116, Aragon 124, Burgundy 192.

## Reform desire

- **Start:** the Papacy object's constructor (`FUN_140db54a0`) leaves reform desire (+0xe4) at 0 and sets its yearly scale (+0xe8) to 1.0.
- **Yearly** (`FUN_140db5a40`): reform desire gains scale × `REFORM_DESIRE_PER_YEAR` (0.002), kept between 0 and 2.
- **Saves (the `reform_desire` key):** England 1444.11.13 has 0.000, France 1445.2.2 has 0.049, England 1517 has 1.121 and Italy 1544 has 1.316. The scale is 1.000 in all four.
  - So the start is 0, as traced, but there is another, larger source: about 0.2 a year at first, slower later.
  - That source is not found. Only `FUN_140db5a40` writes +0xe4 with a plain store, and no reform-desire modifier exists.
  - The yearly loop in `FUN_14075e260` walks the religions (the manager from `FUN_140099b60`; each religion's Papacy at +0x578), so the yearly term runs once a year.
  - The likeliest other source is events: many Catholic and flavor events in the `on_bi_yearly_pulse` random lists (catholic_flavor.4 and others) have `add_reform_desire` (0.002 to 0.03), now an effect in Mercator.
- **Pulses:** the bi-yearly pulse had never run in the simulated year, because every country shared one phase. Now each country's pulses are staggered by its index, an approximation of EU4's spread, which is not traced.
  - With that, the declare study's AI year runs 631 events instead of 175, and reform desire reaches 0.021 after the year. The 1445.2.2 save has 0.049 after 83 days, so part of the source is still missing.
  - A likely rest: the sell-indulgences diplomatic action (common/new_diplomatic_actions, `can_sell_indulgences`, the Papal
    State's government) adds 0.0025 per sale; about 20 sales in the 83 days would make up the gap. Whom the Pope sells to
    is the AI's choice, so it waits with the AI work (inferred; the sales are not in the save).
- **Mercator:**
  - `preview_reform_desire_year`;
  - the `reform_desire` trigger;
  - the `add_reform_desire` and `add_reform_desire_scale` effects.

## define_heir / define_ruler / define_consort: the birth date (partly traced)

- FUN_140654e40 (the effect) calls FUN_140656db0 with a person whose birth date starts at 0x29c77f8 (hours; about year
  5001) and a seed from the scope's random state.
- FUN_140656db0: an `age` of 1-99 (effect +0x438) sets birth = today - age x 8760 hours. For effect type 1 (+0x43c; the
  checks around it point to the consort) a birth whose FUN_1400cfd70 value is below 10 is replaced by a random age
  between AGE_OF_ADULTHOOD (15) and MAX_QUEEN_AGE (360-day years, the mean of two rolls). Then any birth whose
  FUN_1400cfd70 value is below 10 becomes today.
- FUN_1400cfd70 is the year: (hours - 43,800,000) / 24 / 365, so the placeholder 0x29c77f8 is 1.1.1 (year 1). A birth
  year below 10 means "not set", and it becomes today: an heir without `age` (or with age = 0) is born on the day of
  the effect. Mercator does that for define_heir (define_ruler without an age is not changed: the type numbering of
  +0x43c is not settled).

## Imperial authority (Holy Roman Empire)

- Monthly change (FUN_140707aa0, its tooltip keys in brackets), with the emperor's modifiers:
  - +0.1 when no member is at war with another member (PEACE_IN_EMPIRE);
  - free cities, at most MAX_FREE_CITIES (12) + max_free_cities, x IMPERIAL_CITY_IA (0.005) x (1 + free_city_imperial_authority);
  - princes (FUN_140708c60): members / HRE_PRINCE_AUTHORITY_THRESHOLD (25) x IMPERIAL_AUTHORITY_FROM_PRINCES (0.075) -
    0.075, x (1 + imperial_authority) when positive, / (1 + imperial_authority) when negative;
  - LACK_OF_ELECTORS_HIT (-0.1) per elector missing below DESIRED_NUM_OF_ELECTORS (7) + max_electors, and per elector
    that is a subject;
  - HRE_HERETIC_PENALTY (-0.01) per heretic member, halved after the Peace of Westphalia;
  - HRE_FOREIGN_CONTROL_PENALTY (-0.005) per empire province owned by a non-member or by a member that is a non-member's
    subject;
  - + imperial_authority_value; a positive total x (1 + imperial_authority).
- Checked: the 1444.11.13 save (78 members with the capital in the empire, 12 free cities, 11 + 10 foreign-held
  provinces, no wars) gives 0.214 a month; the saves go 20.000 -> 20.642 over the three monthly ticks to 1445.2.2.
  Mercator's start value: 0.214.
- Not modelled: the emperor's reforms and actions (the player's or the AI's), elections, the Reformation's effect on
  the empire's religion.

## Ruler personalities

- **Count** (`FUN_140312c50`, the country update): an adult ruler (`AGE_OF_ADULTHOOD` 15) has 1 personality, a second after `FIRST_EXTRA_PERSONALITY` (10) years of rule, and a third after `YEARS_PER_EXTRA_PERSONALITY` (15) more. That is at most 1 + `MAX_EXTRA_PERSONALITIES` (3).
  - Heirs and consorts are counted by age instead (`FUN_140a500e0`): 1 at 15, 2 at 25, then one more every 15 years, at most 3. They are picked through `heir_allow` / `consort_allow`.
  - A crowned heir keeps its personalities.
- **Pick** (`FUN_140a4f9f0`): one is drawn uniformly from a list.
  - The list holds every personality the ruler lacks whose `ruler_allow` `allow` holds.
  - Each appears as many times as its weight, in whole points: the chance base 1 (`FUN_140ab4650`; the role's base is 0) + the `factor` of each `chance` modifier whose conditions hold, in `ruler_allow` and the general `chance`.
- **The 1444 save:** rulers already have many rolled personalities two days in (calm 56, bold fighter 54, well connected 50 ...).
- **The top-level `allow`** (`always = no` for the special ones such as `orangist_stadholder`) is checked for every role (+0x188).
- **Mercator:**
  - `preview_ruler_personalities_month` runs at the start and monthly, and `ruler_has_personality` is decided once a ruler's personalities are rolled. Regencies get none.
  - The flag is set before the pick, so conditions such as `NOT = { ruler_has_personality = careful_personality }` decide.
- **Declare study at the start:** 650 rulers with 1,115 personalities. Most common: scholar 55, well connected 52, just 52, well advised 51, bold fighter 47, architectural visionary 47. That is a spread like the save's.

## had_recent_war and last_war_ended

- `had_recent_war = N` (FUN_140c86d70): true while the country is at war (country byte +0x289b). Otherwise it takes the
  last war's end date (country +0xd0c) and today as `year x 12 + month`, subtracts, divides by 12 (truncated) and is
  true when that is at most N.
- Start values (checked against the 1444 save, England1444_11_13): a country in a history/wars war at the start has the
  start date; one that left wars before the start has its last `rem_attacker`/`rem_defender` date (102 of 102); one with
  no wars has 1.1.1. Countries whose history only names later wars get dates after the start in the save by a rule not
  identified (121 of the 164 existing ones); Mercator leaves theirs unknown, so the trigger stays undecided for them.
- A peace sets the date to the peace day for both sides (inferred; eu4.exe's peace code not traced).

## Opinion: cores, claims and the AI's wanted provinces

- Correction: have_core / have_claim are flat. The opinion function (FUN_1403d32b0) adds have_core once when the
  holder's relation with the other has flag 8 at +0x45 (the save's has_core_claim), else have_claim once for flag 4
  (has_claim). Table offsets: 0x410 have_core, 0x3e8 have_claim, in the static opinion table built by FUN_140949740
  (0x28 per entry; from some entry after border_friction at 0x848 the listed names run one entry behind).
- FUN_140426b40 (tooltip THEY_DESIRE) is the AI's wanted provinces: for an AI-run holder (FUN_14075cb10) with a
  wanted-province list (holder +0x470), want_your_provinces (0xc30), want_subject_provinces (0xc58) or
  want_your_and_subject_provinces (0xc80), each -15, x the number of wanted provinces x the strength factor below.
  The AI's wishes are not modelled, so Mercator widens the range by 0..-200 where an AI holder borders the other or
  has a core or claim on its land (an assumption about which pairs carry wishes).

- Religious schools (FUN_1403d32b0, after the historical friend / rival terms): when both countries' religions use
  schools (country +0x28b8, a check through its vtable +0x88) and share the religion's school set, the same school gives
  same_religious_school_relation (table 0xc08, +10) and different schools give religious_school_relation (0xbe0, +25) x
  the schools' relation (FUN_140dacc70 +0x28; the enum hate / ambivalent / like, taken as -1 / 0 / +1). At the start
  (both 1444-1445 saves) Sunni schools are ambivalent to each other and hate the Shia ones. Schools come with Cradle of
  Civilization, which this install does not have active, so Mercator leaves the term out.

### The strength factor

- FUN_140426b40 scales have_core / have_claim opinion by a factor from the two countries' cached strength (country
  +0x96c8, an int64; computed by FUN_14093ca70 when negative).
- Strength = military tactics x (max manpower in thousands + 2 x the land force limit), at least 1. Military tactics
  is the technology's value (tech object +0x58) plus the military_tactics modifier (index 0x1e0), without discipline.
  Max manpower is country +0xdbc (FUN_14034d160: provinces' manpower, global_manpower x (1 + global_manpower_modifier),
  at least 1000 thousandths). The land force limit is FUN_140347b60 (land_forcelimit, index 0x36, and more).
- In 1/32768 units, ratio = (holder + 32768) / (other + 32768), i.e. (holder + 1) / (other + 1). r = round(ratio x 1000);
  below 1000 r becomes r - (1000 - r) / 2, at least 50; otherwise 1000. The opinion is round(base x r / 1000), at least
  -200.
- tech_difference = N (FUN_140bfc090): the sum over adm/dip/mil of this country's level minus PREV's is at least N.

## Province tax

- FUN_140a10480 (its callers pass no base term): monthly tax = base tax / 12 x max(0, local_tax_modifier +
  global_tax_modifier) x (1 - autonomy) (the multiplicative autonomy static), plus the province's flat tax_income.
- The province's local_tax_modifier holds the statics city (+0.25), core (+0.75), same_culture_group (-0.15) or
  non_accepted_culture (-0.33), intolerance (+0.1 x negative tolerance) and unrest (-0.02 a point), with buildings and
  province modifiers. A cored city of an accepted culture sums to 1.
- Mercator has city, core and culture. Against the 1445.2.2 save's last-month tax, 255 of 665 countries are within 2%;
  adding intolerance gave 241 and unrest 252, so both are left out for now: the save's month has 83 days of play behind
  it (estate privileges, stability, events), and which inputs differ is not settled.

## Estates' country modifiers

- FUN_14092ece0: each estate gives country_modifier_happy at loyalty >= ESTATE_HAPPY_THRESHOLD (60), _angry below
  ESTATE_ANGRY_THRESHOLD (30), _neutral between (common/estates), scaled by FUN_140717910 from the estate's influence
  (clamped 0-100): 0 at 0, 0.25 below ESTATE_INFLUENCE_LEVEL_1 (20), 0.5 below LEVEL_2 (40), 0.75 below LEVEL_3 (60), else 1.
- With it (the clergy's +0.2 tax and the others), 484 of 665 countries' tax is within 2% of the 1445.2.2 save, from 273.
- The flat national tax (all_nations' global_tax_income 12) is not scaled by the tax modifier (Kaunas: 12 + 3 x 1.3 = 15.9).

## Empires accept their culture group (inferred)

**What the 1445 save shows** (6 DLCs, at 70 days). The same-group provinces of the three rank-3 countries have the start autonomy of accepted cultures, not 5:
- Ming has 80 such provinces, at 3.0 (jin, wu, xibei …). Mercator had 5.7.
- Ethiopia and Austria show the same.
- Every rank 1–2 country's same-group provinces have 5.

**Ported.** An empire's accepted cultures now include its culture group, set at the start, so start autonomy, tax and the other culture terms follow.
- Same-group provinces right: 160 → 243 of 257.
- Ming's tax: 31.83 → 36.47 (save 36.33).
- The 1444 save (21 DLCs) does not show this, and the eu4.exe rule is not traced.

## AI diplomacy: what the first 70 days hold, and the AI's rivals (traced, not ported)

**What the AI does early.** The 1445 save against the history at the start, all of it AI work in the first 70 days:

| Action | New |
|---|---|
| Alliances | 336 |
| Royal marriages | 230 |
| Improve-relations envoys | 459 |
| Casus belli | 584 |
| Guarantees | 28 |
| Enforced trade power transfers (leagues, subjects) | 17 |
| Rivals | 1,122 |

Mercator's AI does none of these.

**Rival choice (`FUN_14013f5e0`, ai.cpp).**
- The wanted number is half the candidate list (country +0x6a8), at least 1 when there are candidates, at most `NUM_POSSIBLE_RIVALS` (3).
- Candidates come from the valid-rival list (+0x698) and a second list (+0x2218). Each must pass `FUN_1403d1c30` (can rival) and score above 0 on `FUN_14013f200`. The pick is score + (rand % score) × 2, highest.
- With the slots full, the worst current rival (scored the same way) may be replaced.
- The command is vtable 0x141c55138; its execution is `FUN_1402aaaa0`, which sends `RIVAL_SET`.

**The score (`FUN_14013f200`).**
- **Base:** the AI's strategy value for the target, `FUN_14017d730(country +0x3d8, target)`: the AI strategy layer, not ported. It is raised to 100 for countries on a list at +0x1548 and for special tags.
- **Trust:** + (50 − trust) × 2 when trust is below 80.
- **Opinion:** × 1.5 for a country on the +0x2218 list or with opinion below −50; ÷ 1.5 at opinion 50 or more, again at 100.
- **Then:** ÷ 4 when `FUN_1403b8fe0` holds, × 2 for `FUN_1403b9120`, × 2 for the target at +0x738.
- **War:** halved at war (0 in some war states).
- **Same type:** ÷ the target's own candidate count when the two pass the same `FUN_1403c8bd0`; else × 2.
- **Claims:** × 2 with the relation flag +0x45 & 8 (a claim).

**Can rival (`FUN_1403d1c30`).** An existing rival stays; otherwise the target must be on the +0x698 or +0x2218 list, and pass `FUN_1403d1e00` / `FUN_1403d2080` / `FUN_1403d2220` (the valid-rival tests, not read).

**What it needs.** Rivals, like the AI's attitudes, the alliance and trade-league scores and the action queue, rest on the AI strategy layer (country +0x3d8). That layer is the foundation the diplomacy port needs first.

**The strategy layer (traced as far as its inputs).**
- **The value.** `FUN_14017d730` is a lookup in a per-target hash map on the AI object (country +0x3d8, map at +0x2e0, value at entry +0x18). `FUN_14017eb30` sets it. Its writers are `FUN_14018b370`, ai_strategy.cpp's `RebuildEnemyList` (about 780 decompiled lines), and `FUN_140763b70`.
- **`RebuildEnemyList` takes, per target:**
  - its provinces (+0x1344), with its subjects' and, for a subject, its overlord's;
  - the AI's wanted provinces (AI +0x98): their values, with flags at 200 and 400;
  - a strength ratio, development capped at 5000;
  - distance against `DIPLOMATIC_INTEREST_DISTANCE` (× 1.33 per point inside);
  - opinion (× −0.25);
  - claims and casus belli (`FUN_1403ae8f0`), can-rival, alliances, and its subject relations.
- **What that needs.** The AI's province-conquest evaluation (the wanted-province list), another subsystem.
- **The dependency chain.** Rivals, attitudes, alliances and trade leagues need the strategy values; the strategy values need the AI's province wishes. That is the full AI diplomacy foundation, a multi-part port.

**`CAIStrategy::Recalculate` (`FUN_140182580`), the strategy layer's entry point.**
- **Order.** `FUN_14017b400`, then the AI personality draw (once), then `FUN_14017dff0`, `FUN_140182800`, `FUN_140184360`, `FUN_140184180`, `FUN_14017db00` and `FUN_1401802c0`. The pieces log as `CalcAttitudes`, `CalcObjectives`, `RebuildThreatList` and `RebuildEnemyList`, with the score adders `AddRivalScore`, `AddThreat`, `AddBefriend`, `AddProtect` and `AddAntagonize`.
- **The personality draw (ported).**
  - Each personality's chance weight is its factor × each modifier block's factor whose triggers hold, at most 300000. A factor of 0 rules it out.
  - The weight takes ±400 of noise (`FUN_14018f0b0`) only when the game option at +0x23a3 is set.
  - Each personality then rolls rand % weight, and the highest wins.
  - **Against the 1445 save.** Mercator draws 130 militarist, 153 balanced, 186 capitalist and 196 diplomat, against the save's 203, 166, 148 and 148. The difference is in chance triggers Mercator cannot decide at the start (rivals, wars).

**`CalcObjectives` (`FUN_140184360`): the order to port.**
- **Setup.** It clears the objective list (AI +0x348) and flags capitalist and colonialist AIs with more than 4 provinces.
- **The steps.** Unless the AI is locked (+0x81), it runs:
  1. `FUN_14017b1a0`;
  2. `FUN_1401829b0` (skipped in some states);
  3. `FUN_140183420`;
  4. `FUN_1401839d0`;
  5. `FUN_1401855c0`;
  6. `FUN_140186ac0`, when AI +0x50 or +0xc0 is set;
  7. `FUN_14018aa50`;
  8. `FUN_140187ad0`;
  9. `FUN_140189e70`, merged into AI +200;
  10. `RebuildEnemyList` (`FUN_14018b370`), into +0xf0 and +0x2c0;
  11. `FUN_14018c8f0`, into +0x118 and +0x168;
  12. `FUN_14018dd00`.
- **The merge step.** Each list is merged with `FUN_14017fc00`. The enemy list (+0xf0) then drops entries already covered by the AI's wanted provinces (+0x98) or a positive entry in the maps at +0x188 / +0x1b0.
- **Size.** Each step is several hundred decompiled lines. This is the AI diplomacy foundation, ported in this order, one function per step, each checked against the 1445 save's rivals, alliances and attitudes.
- **The steps surveyed** (decompiled lines, log strings):

  | Step | Lines | Log strings / role |
  |---|---|---|
  | 2 `FUN_1401829b0` | 351 | "vAIGoodness for %s", "Building strategy for %s. Decision: %s. Weight: %d": the AI's decision weights, not provinces |
  | 3 `FUN_140183420` | 232 | — |
  | 4 `FUN_1401839d0` | 163 | — |
  | 5 `FUN_1401855c0` | 711 | "AddAccessScore for %s from %s": military access |
  | 6 `FUN_140186ac0` | 607 | reads the wanted provinces (+0x98, a list of province id +0x10 / value +0x14) into a per-target score: (8 × … + 10 × …) × (level + 1) / 3 + rand + 1000 × the province's value |
  | 7 `FUN_14018aa50` | 335 | "Is CelestialEmpire", "wants subjugate": subjugation wishes |
  | 8 `FUN_140187ad0` | 76 | — |
  | 9 `FUN_140189e70` | 385 | "RebuildThreatList", "AddThreat": threats |
  | 11 `FUN_14018c8f0` | 695 | "Border Distance %d", `ai_diplomat`; reads +0x98 |
  | 12 `FUN_14018dd00` | 153 | — |

- **The wanted provinces (+0x98) come from step 8, `FUN_140187ad0`.**
  - It runs `FUN_140191f30` over the game's province list (game +0x1c90) with a callback that scores each province into (province, value) pairs, sorts them (`FUN_140193270`) and adds each to the AI with `FUN_14017e630(ai, province, value)`.
  - The per-province score is `FUN_140187c00(ai, province)`, ai_strategy.cpp (1,298 decompiled lines). It reads `CONQUEST_INTEREST_DISTANCE`, and is found through that define's readers (also `FUN_140395c70`, and `FUN_140183db0` / `FUN_1403f6f00` for the next define).
  - Its early exits return 0 (not wanted) or 200 (a flat value when the province passes `FUN_140a0fbf0` under a game rule at `DAT_14233ff30`).
  - It then weighs the province by the AI personality (`ai_capitalist`, `ai_diplomat`, `ai_militarist`, `ai_balanced`, `ai_colonialist` branches), distance, ownership, claims and cores (`FUN_1403739f0`, `FUN_140a1def0`, `FUN_1409facc0`, `FUN_140180f70` …).
  - Next: read it in full and port it, then check the wanted provinces against the rivals and casus belli the 1445 save shows.
  - **Lines 1–300, structure** (predicates not yet identified, by address):
    - **Returns 0:**
      - a province without +0x338;
      - one the AI owns;
      - a province of a terrain or type flag (+0x28 +0x228 bit 3) unset;
      - one flagged +0x959 & 0x10 that the AI has not discovered (bit array +0x5e0);
      - checks for the curia or papal holder (`FUN_14040a790`, game +0x15e0);
      - both countries under `FUN_1403d7f90` unless game +0x1ad0.
    - **Flat 200** when a game rule (`DAT_14233ff30`) holds and the AI's per-country table (game +0x1d48) allows, if `FUN_140a0fbf0(province, ai)`.
    - **The score starts at a base `local_1c0`:**
      - +500000 for province 1020 (0x3fc) under two religion or culture tests;
      - +300000 when the province is on the AI culture-group list (+0xf30 +0x590) and the owner's group differs;
      - with no AI → owner relation entry: +100000, or +150000 when `FUN_140099e40` / `FUN_140129220` hold, when `FUN_140098840(province, ai)` (a core or claim?);
      - −50000 for each other core holder that `FUN_1403739f0(ai, holder)` accepts;
      - returns 0 when `FUN_1403c4e90(ai, owner)` holds.
    - **Then:**
      - +50000 from `FUN_1409f8450`'s first flag, with an overlord / alliance condition through +0x14b0 +0x8a0;
      - −30000 from its second flag, unless the owner's relation says otherwise (returns 0 then).
    - **The next block** starts from (the AI's province count + 2) × 30, compared with the squared distance `FUN_140a14870` when the AI's +0x1400 is 1.
  - **Helpers identified:**

    | Function | Meaning |
    |---|---|
    | `FUN_140099e40` / `…e00` / `…e80` / `…ec0`, `FUN_140129220` | the AI personality is `ai_militarist` / `ai_diplomat` / `ai_capitalist` / `ai_colonialist` / `ai_balanced` (the personality from `FUN_14018fe70`) |
    | `FUN_140098840(province, country)` | the country holds a core on the province (province +0x490 list) |
    | `FUN_140a0fbf0(province, country)` | the province is on the country's list at +0x13c0 (claims, inferred), under a game-rule gate |
    | `FUN_1403c4e90(country, other)` | `other` is on the country's list at +0x2148, gated by game state +0x2150 +0x34 |
    | `FUN_14040a790(country)` | a government attribute test (`FUN_1407ace30` on the reform data) |
    | `FUN_1403739f0(country, other)` | a relation test: `other` in the relation entry's list (+0x1510 → +0x80), or through the overlord (+0x18f0) |
    | `FUN_1403d7f90(country)` | the top overlord's capital province has flag +0x958 & 0x20 |
    | `FUN_140a14870(a, b)` | the squared map distance between two provinces |
    | `FUN_1409facc0(province, country, flag)` | reach: the same superregion or continent chain (+0x340) or within a distance |
    | `FUN_140180f70(ai)` | an HRE or emperor test (game +0x15e0 emperor, +0x1620, +0x1ad2), true for the emperor or a large (development ≥ 200,000‰) qualifying country |
    | `FUN_140a1def0`, `FUN_140a226a0` | province-relation tests over the province's +0x168 list (not read) |
  - **Lines 300–620, the border block** (unless the AI has one province and the squared distance exceeds ((its province count + 2) × 30)²):
    - It walks the province's neighbours (+0x28 +0x168, entries of 0x24 bytes, kind at +0x1c; kind 3, probably sea, skipped).
    - A neighbour counts as the AI's when the AI owns it, or its owner's top overlord (+0x18f0 chain, `FUN_1403d7b60`) is the AI and the AI's and the owner's top overlords differ.
    - Each such neighbour's area (+0x340) is collected once. A flag is set when one lies in the AI capital's area (+0x14b0 +0x340).
    - Without an AI neighbour it tests `FUN_140a1def0`, the province's land flag (+0x228 & 8) and the same owner. Through the province's area list (+0x340 +8) it can still mark the province as bordering.
    - **If bordering:** +20000 (+40000 for `ai_militarist`), +20000 more when a neighbour is in the capital's area.
    - **With game +0x1b50 = the AI** (a per-game designated country): the AI's per-owner map (+0x110, bucket count +0x10c) entry for the province's owner with value ≥ 100 and the relation byte (+0x1510 entry +0x1e) below `DAT_14233dbb4` gives +5000, or +50000 when bordering.
    - **More than one neighbouring area:** +50000, or +500000 when one is the capital's area and the province's top overlord differs from the AI's.
  - **Lines 620–870, religion, trade, claims and the HRE** (`local_1c0` is the running score; field meanings are inferred unless traced):
    - **Shared religion (+0x440):** when `FUN_1402fc3e0(ai, province +0x440)` fails, each other country's capital-slot entry (game +0x1ca8 +0x3250, stride 0x2e10) with the same +0x440 counts 1000. With a count in (0, `DAT_14233e53c` × 1000] the score gains `DAT_14233e53c` × 10⁶ / count × 10, so the fewer holders the larger the bonus.
    - **Trade (+0xe8, probably the trade node):** when `FUN_140a226a0(province, ai)` holds, and the province's +0x458 +0x80 flag is set or `FUN_1402d2250(ai, province)` ≤ `DAT_14233e540`, and `FUN_140b4e020(ai +0x2198, node, ai)`: +30000 (+60000 for `ai_colonialist` / `ai_capitalist`); with the +0x458 +0x80 flag instead +100000 (+200000).
    - **The province's +0x4c0 tag list** (claims, inferred; cores are +0x490): when the AI is on it, is not `ai_capitalist` or `ai_diplomat` and `FUN_1403739f0(ai)` fails: +40000 (+60000 `ai_militarist`).
    - **Reach** (when bordering, or the AI's development +0xe1c ≥ 200,000‰ and `local_res18`): `ai_militarist` +20000 when `FUN_1409facc0(province, ai, 1)` fails; `ai_colonialist` +20000 when it holds.
    - **HRE province** (+0x958 & 0x20) without an AI core, unless the owner's `FUN_140180f70` holds: −10000 (−40000 when the AI's capital is in the HRE, −100000 when the AI itself passes `FUN_140180f70`, `local_150` when the AI is the emperor). Doubled for `ai_diplomat`, halved for `ai_militarist`.
    - **Coastal** (+0x28 +0x22a & 2), when bordering or `local_res18`: +20000 when the AI capital's trade entry (+0xe8 +0x18, stride 0xc0, byte +0xad) is set and the score is positive or the AI is militarist / balanced / capitalist; otherwise +10000 under `FUN_140b593b0`.
    - +20000 when the AI's +0x2891 byte is set.
    - **The AI's subjects (+0x1a18):** each subject on the province's +0x4c0 list, holding a core, or passing `FUN_140a0fbf0`: +10000 (+20000 militarist / balanced), +20000 more with a core.
  - **Lines 870–1022, the owner** (only when bordering, `local_res18`, or `bVar2` with development ≥ 200,000‰ and militarist / balanced):
    - When the owner's top overlord, or the owner, is on the AI's +0x2248 list or passes `FUN_1403c4e40(ai, …)` (an enemy or rival relation, inferred): +20000 (+40000 militarist / balanced).
    - Unless the AI is `ai_diplomat` / `ai_capitalist`: +20000 (+40000 militarist) when the owner's government passes `FUN_1407ac920` (on the reform data `FUN_14040a6d0`).
    - For militarists and balanced AIs, and others only when the province shares the AI capital's reach (`FUN_1409fabe0`): +30000 when the province's religion (+0x440) is the AI's (+0x1228), else +20000 under `FUN_1402fc3e0`; +20000 (+40000 militarist) when the owner's culture group (+0xf30 +0xd8) differs from the AI's and `FUN_14036e300` fails.
  - **Lines 1022–1289, the tail:**
    - When both the province and the AI capital are in reach of the AI capital (`FUN_1409fabe0`): score = (score − 50000) / 10.
    - A score below 1 returns 0.
    - +20000 when the owner is on the AI's +0x2248 list; +20000 when `FUN_1403c4e40` holds.
    - **Bordering provinces:** +20000 per neighbour of kind 1; + 2 × `FUN_140a0d6b0(province)` (development, inferred); + 5 × the sum of the province's building values (`FUN_1408e6bd0(building +0x30, 0xf)` over +0x2f0), ×10 instead for `ai_capitalist`, ×2 for `ai_colonialist` in reach, halved for militarists, doubled when `local_1c4` is 0; +20000 with the +0x458 +0x80 flag.
    - **Scale:** × 1.5 when the AI's bit at (AI tag × game +0x21bc + province +0xe8 +0x120) in the game bitmap +0x2220 is set, else × 0.5.
    - **Resistance:** r = province +0x520 + modifier 0x100, at most 1000; halved when the AI is on the +0x4c0 list; otherwise doubled, except halved for militarists, unchanged for balanced AIs and doubled when the AI's government passes `FUN_1407ac920` with +0x1280 +0x50 ≤ 4. Without an AI core the score loses `DAT_141dc188c` × r / 1000.
    - **Revolts, not strength (identified):** country +0x1fc8 is the number of revolts. It is read by the `num_of_revolts` (token 0x297b) and `revolt_percentage` (0x297c, trigger factory `FUN_140b8ba90`, class vtable 0x141d00ec8, triggerimplementation.cpp:0x15dd) triggers. So this term is about rebellions. At the start nearly every country has 0 revolts, so the term turns on the government test `FUN_1407acfa0`. The original reading follows. When the owner's +0x1fc8 is below max(5, the AI's +0x1fc8) and the reform tests (`FUN_1407acfa0`) allow, the AI holds no claim or core and the owner's capital shares the province's +0xe8: −200000 (−100000 balanced, −50000 militarist).
    - **Relation with the owner** (the AI's +0x1510 entry, stride 0x48): when `FUN_1402c5ac0` holds (a truce, inferred) and the AI has no core: −50000, and with the entry's byte +0x1e × 1000 above 50000 another −3 × (that − 50000) (×2 for militarists; 4 × byte × 1000 − 200000 for diplomats and capitalists).
    - When `FUN_14093f530` and `FUN_14028d990(+0x240)` hold: −100 × the value at +0x40 of `FUN_140a6aa30(entry)`.
    - The result is the score / 1000, rounded half away from zero, at least 0. That value goes to `FUN_14017e630(ai, province, value)`.
  - **Porting.** About fifteen predicates and a dozen fields are still unidentified (`FUN_1402fc3e0`, `FUN_140b4e020`, `FUN_1403c4e40`, `FUN_1407ac920`, `FUN_1407acfa0`, +0x520, +0x2220, the relation byte +0x1e …; +0x1fc8 is now identified as the number of revolts).
  - **The saves do hold the result.** Each country's `ai = { }` block lists `conquer_prov = { id value }`: 5,534 entries in the 1444 save, 5,415 in the 1445 save, for 1,380 country slots. It also lists `threat`, `antagonize` and `befriend` with values (3,000–4,000 each), and `personality`, `needs_money` and `treasury`. The common values (1, 2, 30, 60, 400, 500 …) match this score's terms after the / 1000 rounding. This is the target for porting the score, and then the attitudes that trade leagues and alliances need.
  - **What adds to the list (`FUN_14017e630(ai, province, value)`, ai_strategy.cpp:0x46d "%s is adding %i value to %i").**
    - It skips the AI's own provinces, and a province flagged +0x959 & 0x10 that the AI has not discovered.
    - Values add up per province (`FUN_14017f790`). Past 1,000 entries the oldest are dropped.
    - **Callers:**
      - the per-province score (step 8, `FUN_140187ad0` → `FUN_140187c00`, above);
      - **mission triggers:** `FUN_140183420` walks every mission whose required missions are done and evaluates its `ai_weight` (factor × holding modifiers, as for decisions, in thousandths). It divides that by the float `DAT_141dc1938` (1000.0, so a mission adds its plain factor) and hands it to each condition of the mission's trigger through vtable +0x58. Province conditions add the province: `FUN_140be79a0` when the province's owner, or controller per the flag at +0x4b, is the AI and the condition does not yet hold; `FUN_140c09a60` for culture conditions on a province, which adds through `FUN_14017e630`, `FUN_14017e7c0` and `FUN_14017e850`;
      - `FUN_140be93e0`, `FUN_140c0b6a0` (other trigger handlers);
      - `FUN_140501290` (a war or peace routine, not read).
    - **Examples in the 1444 save.** Castile wants Granada's provinces at 66–93 and Morocco's at 60. Turkey wants Constantinople at 724 and Mecca, Medina and Baghdad at 250. France wants Bordeaux at 1300 and English-held Normandy at 200–800. The 60 / 250 plateaus look like mission weights; the uneven values are those plus the province score.
    - **Open.** Castile's 1444 tree is `dom_cas_missions_1`–`_5` (DOM_Spain_Missions.txt). Its Morocco mission (`gc_cas_spa_reconquista_four2`, trigger `northern_morocco_area = { type = all … }`) has no `ai_weight` and needs `gc_cas_spa_reconquista_one2`, which is not done. So the save's flat 60 on Morocco's provinces is not explained by this pass alone; missions without `ai_weight`, and area conditions, need tracing first.
    - **The plateaus are more likely the province score.** Its trade term is +30,000, or +60,000 for colonialist and capitalist AIs; after the final / 1000 that is 30 or 60, Castile's values on Morocco and Ifni. Sweden's Gotland (300) fits the core term (+150,000 for a balanced AI) + 50,000 (`FUN_1409f8450`'s first flag) × 1.5 in the tail.
    - **Prototype inputs.** `MERCATOR_MAP_DUMP=<file>` writes each province's EU4 id, area, region, superregion, continent, trade node, coastal, HRE and water flags, and its neighbours. That allows prototyping the score in Python against the saves' `conquer_prov` (scratchpad `conq.py`) before porting it.
    - **Measured on the 1444 save** (5,507 entries with map data, scratchpad `wpdata.py` / `wpfeat.py`):

      | Province | Entries | Most common values |
      |---|---|---|
      | Not bordering, no core or claim | 3,056 | 1 (1,671), 2, 30, 400, 60, 90, 45, 150 |
      | Not bordering, core | 135 | 225 (60), 150, 256, 680, 550 |
      | Bordering, no core | 2,100 | 1, 66, 96, 39, 69, 63, 36, 81 |
      | Bordering, core | 214 | 156, 306, 279, 261, 159 |

      - Bordering values are mostly multiples of 3, i.e. a base × 1.5 (the tail's scale when the AI's bit for the province's area is set; × 0.5 otherwise).
      - Cores not bordering sit at 225 = 150,000 (the core term for balanced and militarist AIs) × 1.5.
      - The bordering bases (44,000, 46,000, 64,000 …) do not track development: 46,000 appears at development 5, 7 and 9. The tail's subtractions (resistance, a stronger owner, truces) must be ported before these can be fitted.
      - **The core term, confirmed** (scratchpad `wpcore.py`). For cores the AI does not border, the value is 225 (150,000 × 1.5) for 60 of 77 balanced and militarist AIs' entries. It is 150 (100,000 × 1.5) for diplomats (9 of 19). Capitalists' cores run higher (Delhi's 550–680 on Jaunpur's and Sirhind's provinces), from further terms.
      - The AI personality changes the terms, and EU4 draws it at random at the start (the save's `ai = { personality }`). A per-country comparison must use the save's personality, not Mercator's own draw.
      - **`FUN_140a0d6b0` is the province's base tax** (scratchpad `wpb2.py`). Among the 1,431 bordering entries without a core or claim whose value is a whole thousand × 1.5, base − 2 × base tax lands on a multiple of 10,000 for 87%. With total development it does so for 16%, base production 76%, manpower 35%.
      - The residuals are then 40, 20, 60, 50, 30, 80, 90, 110 (thousands): the score's 20,000 border terms, 30,000 trade and 50,000 area terms.
      - **The tail's "resistance"** reads province +0x520 plus modifier 0x100, which is `local_core_creation` (the modifier index table). So it is a coring-cost term, near 0 for most provinces.
      - A first fit (border, capital's area, several areas, coastal, same religion) is exact for 237 of 1,431. The religion-count, trade, HRE and owner terms still have to be added.
      - **Wanted provinces and `antagonize` go together.** In the 1444 save, the owner of a wanted province is on the AI's own `antagonize` list for 98% of the entries (95% of those with value 1, 94% with value 2). Only 1–4% of the value-1 and value-2 owners are rivals, and 7–19% threats.
      - The value-1 and value-2 entries are mostly the owner's capital (56% and 78%), and nearly all lie in the AI capital's superregion. They look like a term per antagonized country, not the province score's border or core terms.
      - **The value-1 entries are mission targets (confirmed).** Denmark's value-1 provinces (Dresden, Hesse, Stuttgart, Groningen, Brugge, Königsberg, Bern, Etschtal) are exactly the province conditions of its mission `dan_establish_merc_contracts`, which has no `ai_weight` and no prerequisites.
        - Rule: for every mission whose prerequisites are done and which is not completed, each province its trigger names that the AI does not own gets the mission's `ai_weight` factor, 1 when there is none. The forms counted are `<id> = { … }`, `owns = <id>`, `owns_core_province = <id>`, `controls = <id>`, and `<area or region> = { … }`.
        - Against the 1444 save (tools/eu4_ai_prototype `wpmis.py`, the countries' trees from the save's `country_missions`): this predicts 1,446 value-1 and 197 value-2 entries exactly.
        - With the province score added, the model is exact for 1,898 of 5,507 entries (285 before). The largest remaining groups are 30 (337) and 60 (194) too little (the trade term), and 15 (174) too much.
        - **Ported (mission term, `preview_ai_mission_wants`).** Every AI country recomputes it monthly into `ai_wanted`; the province dump writes `conq TAG id:value` (scratchpad `cmpconq.py` compares it with the save's `conquer_prov`). Against the 1445 save (seed 3): value-1 entries 923 of 1,536 exact, value-2 154 of 267, with 99 provinces listed that the save lacks.
          - Area conditions count only when the area block tests the AI's holding (`owned_by`, `country_or_non_sovereign_subject_holds` or `controlled_by = ROOT`). Counting every area or region condition matched 1,217 value-1 entries, but listed 3,347 provinces the save does not have.
          - The province score (`FUN_140187c00`) is not in Mercator yet.
          - **Tried, not kept.**
            - Visiting only the `if` / `else_if` branch whose limit holds: no change (923). Counting every area, but only in the active branch, cuts the wrong extras from 3,347 to 370, but finds fewer exact entries (881).
            - Adding a province only where its condition fails (evaluated per province, every branch) drops to 355 exact. Makassar (on Sulawesi) then wants Sumatran and Malayan provinces the save lacks, and misses the Borneo provinces the save has.
            - The save's own cases still to explain: Aceh's 2715 has 1, though both `indonesia_palopo_iron` and `indonesia_convert_island`'s `south_sulawesi_area = { religion = ROOT }` name it; Makassar wants Borneo, from a branch its capital does not pass.
            - **The condition handlers (read).** Four condition classes that carry a province id (`owns`-like, country scope) share `FUN_140be79a0` at vtable +0x58: they add the province when the condition fails and its country is the AI. Three province-scope classes share `FUN_140be93e0`: they add the scope's province when the condition fails, its target country is the AI, and it is not negated. These are the ownership conditions (inferred: `owned_by`, `controlled_by`, `country_or_non_sovereign_subject_holds`).
            - **But area blocks with `religion = ROOT` do add.** Makassar wants Borneo's Sunni provinces in the save, from `indonesia_convert_island`'s `<area> = { type = all religion = ROOT }`. So area scopes add their provinces where the area condition fails.
            - **The `if` chain (inferred).** Makassar (Sulawesi) wants Borneo (the chain's `if`) and its own Sulawesi branch, but not Sumatra (an `else_if`). That fits: the `if` body is always visited, and an `else_if` only when its limit holds. Implemented together with the per-province area rule: 821 exact and 196 extras, against the kept version's 923 and 93. Not kept.
            - **Dice in the comparison.** In the 40-day test run, Mercator's Makassar had turned Sunni through an event, while the save's is still animist. So its area conditions held where the save's failed. Part of this mismatch is random, not the rule.
            - **A comparison without the dice.** `MERCATOR_WANT_AT_DUMP=1` recomputes every AI's list when dumping. Against the 1444 save at 2 days (its 21 DLCs): value-1 entries 1,118 of 1,788 exact, value-2 172 of 278, with 111 provinces listed that the save lacks. The area-failure and `if`-chain rules give 873 there, so they are wrong in general, not only muddied by dice.
            - **Solved: the area and `if`-chain rules hold; the earlier tests were wrong.** Those tests evaluated each single condition with `preview_eval_trigger`, which tests a block's children, so a leaf like `religion = ROOT` always came out true. With `preview_eval_trigger_node` the per-province area rule works:
              - an area condition adds its provinces where an ownership, `religion` or `culture` = ROOT child fails;
              - an `if` body is always visited, an `else_if` only when its limit holds.
              - Against the 1444 save at 2 days: value-1 entries 1,531 of 1,788 exact (1,118 before), value-2 197 of 278 (172), 174 provinces listed that the save lacks. Without the `if` rule the extras are 1,618.
            - **Combined with the province-score model** (Mercator's mission term from the `conq` dump, plus tools/eu4_ai_prototype's score): 2,066 of 5,507 entries exact.
              - The next residual groups: 30 too low (304), 1 too low (275), 30 too high (261), 15 too high (213).
              - **A flat 400 too low (145):** provinces of particular rivals that do not border the AI (Scotland → northern England, Aq Qoyunlu → Ottoman and Karaman provinces, Epirus → Naples and Apulia). No source traced so far gives a flat 400. Ruled out against the 1444 save: `historical_rival` (none of the 145) and casus belli (136 of the 145 owners face none from the AI). Also ruled out: the culture-group term (+300,000 when the owner's group differs). 124 of the 145 provinces are in the AI's culture group, and so are their owners. The count term (the loop counts provinces, stride 0x2e10, sharing the province's +0x440 and not the AI's) shows no clear difference either: median culture count 8 against 10–12 elsewhere. Also not `FUN_140501290`: it is the declare-war handler (the target's AI adds 200 antagonize and 100 per attacker province), and the 1444 save has no wars. The source is still untraced.
            - **The partial province score in Mercator, tried.** Core, claim, border, capital-area, several-area, coastal and sea terms, + 2 × base tax, × 1.5. Against the 1444 save, exact entries rise from about 1,790 to 2,046, but Mercator then lists 2,923 provinces the save does not. Only about 480 of those belong to allies, subjects or guarantees; most must come from the subtractive terms not yet ported (the stronger-owner −200,000, truces, core creation). Not kept, since these extras would mislead the attitudes built on the list.
            - **More model tests (1444 save, 2,066 exact as the base).**
              - The merchant-republic penalty (`boost_income`): 2,064–2,066. Only 29 countries are merchant republics at the start.
              - The tail's × 1.5 / × 0.5 bit, guessed as "same area / region / superregion / continent / trade node as the AI capital": 1,786–2,061. Always × 1.5 stays best, so that bit (per AI, indexed by the province's +0xe8 +0x120 object) is something else.
        - **Tried in the model, not kept.**
          - A trade bonus for provinces in the AI capital's trade node: 1,676 or less, against 1,898 without it, also when limited to coastal provinces not bordering the AI.
          - A rival bonus: 1,790–1,871.
          - A militarist border term of 30,000 instead of the decompile's 40,000 gives 1,946. That is too small a gain to override the code.
          - The +30 group not bordering the AI is mostly coastal provinces in or near its trade node (Cyprus → Syria and Cilicia, Athens → the Aegean, Byzantium → the Balkans), so `FUN_140a226a0` / `FUN_140b4e020` is a different trade test, still to be read.
          - **That "trade" term is a colonial one (read).**
            - `FUN_140a226a0(province, ai)` needs the AI's country modifier 0xe6 `cb_on_primitives` or 0xee `cb_on_overseas`. With the first it checks the province's owner type (+0x8a0, vtable +0x40) and reach; with the second, the province's continent object (+0x560) against the AI capital's.
            - `FUN_1402d2250` is the colonial range: the smallest distance from the AI's coastal provinces (+0x2338) to the province, in thousandths, compared with `DAT_14233e540`.
            - `FUN_140b4e020` reads a per-AI bitmap (+0x2198, row = AI index) at the province's +0xe8 +0x120 index.
            - So the +30,000 / +60,000 term is for natives' and overseas provinces the AI has a casus belli on. Few countries have those modifiers at the start, so it is not the source of the +30 group.
          - **Sea adjacency.** The +60 group (106 of 112) and much of the +30 group (95 of 166) are coastal provinces that share a sea zone with one of the AI's provinces, against 125 of the 1,669 exact entries. Counting sea adjacency as full bordering gives 1,861. Letting it only enable the coastal term (+20,000, and +20,000 more) gives 1,952, the best so far. That fits the decompile's coastal block, which fires "when bordering or `local_res18`" (`local_res18` read as sea adjacency, inferred).
      - The model (tools/eu4_ai_prototype) was at 285 of 5,507 exact before the mission term. Treating "same trade node as the AI capital" as the trade test makes it worse (168), so that test is something else.

## Start armies and force limits (1444 and 1445 saves)

**The size (traced, `FUN_1403771b0`).**
- The start army is `STARTING_ARMY_SIZE` (0.75) × the land force limit.
- At war (country +0x289b) it is `STARTING_ARMY_SIZE_AT_WAR` (1.0).
- `STARTING_ARMY_SIZE_REBEL_THREAT` (0.05) × the rebel threat (country +0x1988, not traced) is added when one of the country's provinces is held by REB.
- Mercator raises the full force limit for a rebel-held province: ETH 18, MER 13 and RAS 7, as in the saves.

**The emperor.** EU4 raises the armies before `states_in_hre` / `free_cities_in_hre` apply. Mercator raises its armies once the map is ready, so the emperor's limit is taken without them: Austria 17 against 18 (was 46).

**Subjects.** A subject passes `forcelimit_to_overlord` of its force limit to its overlord's base: vassal 0.1, march 0.2, daimyo_vassal 0.1 through `copy_from`; personal unions and tributaries 0. Askia goes from 6 to 14 (save 13), and the Timurids match at 20.

**When the armies are raised (inferred).** After the country history effects, before the province triggered modifiers. Mercator raised them at import, before the history `if` blocks ran: Ming's Domination autonomy (25 / 10 / 50 by region) takes its limit from 126 to 100, so 75 regiments against the 1444 save's 74 (was 94); Aragon 19 as in both saves (was 21). The obsidian sources (`MAY_obsidian_source`, +1 for Mesoamerican owners) do not count: with them KAQ, KIC and OTO get one regiment more than the 1445 save.

**The 1444 save's Americas.** Every Andean province, 69 of 76 Mesoamerican, 8 of 10 South American and 7 of 96 North American provinces have autonomy 100, none in the 1445 save, and nothing in the game files sets it; the save also has Castile's `new_world_discovered` flag on 1444.11.12. Its Mesoamerican armies (Aztecs 5, most others 4) follow from that autonomy and are not taken as a target.

**`vassal_forcelimit_bonus` (inferred).** It multiplies both vassal terms, the static +1 per vassal and the subjects' share. Orissa's `nayankara_reform` (+1) with four vassals: 15.5 + 4 + 1.3 = 22.1, so 16 regiments as in both saves (12 before). The 1445 save shows Orissa already on `plutocratic_reform` (no Dharma) yet with 16, so the armies come before the start's reform check. Orissa, Ceylon and Vijayanagar exact; Ayutthaya 21, matching the 1445 save but not the 1444 save's 19.

**Results.** Start regiments are exact for 592 of 665 countries against the 1444 save (571 before) and 537 against the 1445 save (513).

**Open.**
- **Province force limit and autonomy (inferred).** A province's own `land_forcelimit` (grain's 0.5, buildings) is kept × (1 − autonomy), like the development term. Exact start regiments 586 → 588 (1444) and 528 → 532 (1445); dropping the term instead falls to 527. Lithuania: 24 against 21 (1444), exact against the 1445 save. Naval force limit is left unscaled (not checked).
- **Denmark** (18.8: development 11.8 + 6 + 1 vassal). The save's 21 regiments need 28. Personal unions pass nothing (`forcelimit_to_overlord = 0`).
- **Byzantium and Orissa.** One to four regiments short.

## Tax and estate privileges after 70 days (1445 save)

**Privileges.** `MERCATOR_PROVINCE_DUMP=ALL` now writes `privileges TAG ...`: history and AI-granted privileges together. Against the save's `granted_privileges` (scratchpad `cmppriv.py`), 645 of 665 countries are identical after 70 days. The rest:
- **The AI's monarch-power privilege.** Nupe, Makuria and QAR took the church's `religious_state` (adm) in EU4; Mercator gives `nobility_primacy` (mil). Jenne, Kangaba and Wadai took neither in EU4 although their crown land (40%) passes `ai_will_do`. Not resolved.
- **Different history privileges.** Livonia's bishoprics (Mercator) and the save's `clerical_oversight` / `influence_temples`; Norway's `danish_nobility`; England's `english_villeinage`. The player, France, grants none in the save.

**Tax (within 2% for 523 of 665).** The misses have different causes:
- **Specific to that game.** Ingria entered a personal union with Lower Bavaria; Livonia's clergy fell to 16 loyalty, below the angry threshold; rebels hold Utrecht's Oversticht.
- **Intolerance (now applied).** The `intolerance` static gives local_tax_modifier +0.1 × a negative tolerance of the province's religion. It was first ruled out because Mercator's country tolerance held only base values, religion and traditions; the Indian sultanates' `indian_sultanate_reform` (tolerance_heathen +3) and similar reforms were missing, so Bengal or Delhi lost tax the save keeps. The tax term now reads the full country modifiers plus the religion's block (inferred from the 1445 save):
  - the legitimacy static's share (+1 at 100) is taken out: West Africa's and Burma's heathen provinces fit −0.3 (tolerance −3), not −0.2;
  - provinces of the country's secondary (syncretic) religion pay none: the Tengri hordes (Jianzhou, Khorchin …) match the save only without it;
  - its trade_goods_size_modifier (+0.1 a point) is not applied: production within 2% fell from 481 to 479 with it (Kalinga 1.077 → 0.832).
  - Open: Sunni–Shia heretic provinces fit −1 rather than −2 (Yemen, Aden, Khorasan), and Bengal, Jaunpur and Gujarat need −1 where Mercator has 0; Poland, Mazovia and Muscovy pay nothing in the save.
- **Piety.** `positive_piety` (legalism: global_tax_modifier +0.2, manpower +0.2, technology cost −0.1) is now applied, scaled by piety above 0. Tafilalt, Morocco and the Mamluks become exact; Muslim tax within 2% 60 of 92 (57). `negative_piety` is left out: its piety_church_loyalty_modifier (−0.1) took Qara Qoyunlu's clergy to 29.5 (angry), while the save's mystic countries (QAR −0.65, MSY −0.9, ARL −0.9) hold 30.5–30.7 like everyone else.
- **Result:** tax within 2% for 528 of 665 countries (513 before). Of the largest misses, Geneva/Savoy (flavor_swi.201, a 50/50 AI choice), Ingolstadt (the Bavarian personal union, new_flavour_bav.14) and Utrecht (rebels hold Oversticht) are random outcomes of that game.
- **Province unrest against the save's `average_unrest`** (scratchpad `cmpunrest.py`; within 0.05 for 36 of 665 countries before, 286 after):
  - the religion term now takes the full tolerance: country modifiers (reforms, ideas, the legitimacy static's +1 at 100) plus the religion's block. France's own provinces are −5 (3 base, Catholic +1, legitimacy +1); 253 countries had been exactly 1 too high (166 within 0.05);
  - a province of the secondary (syncretic) religion counts as the country's own: the Tengri hordes were 4–9 too high;
  - the religion's own `country = { }` block, which start_modifiers does not hold, is added to national unrest (animism and totemism −1, nahuatl −2), and to tax (protestant +0.1) and goods (ibadi +0.1).
  - Open: Munich, Trier, Bohemia, Utrecht, Athens and Mewar have 5–11 more unrest in the save (rebels, missionaries, events of that game).
- **Polled events (inferred).** 15 vanilla events have neither `mean_time_to_happen` nor `is_triggered_only` (polynesian.25's Makahiki, flavor_swi.3, central_african.9, flavor_turkoman.7 …). EU4 fires them soon after their trigger holds: the 1444 save has Kauai's `makahiki_mod` (120 days) expiring 1445.3.12, so taken on 1444.11.12, and the 1445 save Maui's and Oahu's around 1444.12.1. Mercator skipped them; it now rolls them with a mean of one month.
- **The comparisons move with the dice.** `MERCATOR_EVENT_SEED=<n>` sets the event dice (default 1444). With the same code, seeds 1–3 give tax within 2% for 535–540 countries and production 464–469, where seed 1444 gave 528 and 482: merchant-republic shares in a few trade nodes (the Bavarian and Swabian HRE minors +2.7%, the Deccan +3.1%, Aragon +9.8%) depend on random outcomes. A change worth less than about 8 countries on one seed needs several seeds to judge. With polled events: seeds 1444 / 3 give tax 538 / 538, production 467 / 465, unrest 287 / 287.
- **Production misses that are dice, not rules.** The save's `produced_goods_value` (goods produced per country) separates goods size from efficiency. Of the one-province countries, 181 produce exactly base production × 0.2 and 16 exactly × 1.1 (Crimea's silk, Navarre, Rüstringen, Dahomey, Togo, Salinan …). The × 1.1 is `industrious_personality` (global_trade_goods_size_modifier +0.1), rolled for the ruler at the start (Ragusa's ruler has it in a 1444.11.11 history entry). Mercator rolls personalities with its own dice, so these countries miss by 10% at random. Navarre also has +0.1 efficiency from its `seat_in_parliament`.
- **AI trade leagues** remain the largest rule gap in production (the members produce up to × 1.95). Their acceptance score (`FUN_1403a1a60`, terms above) needs AI attitudes, which Mercator does not have yet.

## AI decisions (traced, ported)

- **Where.** The AI tick `FUN_1400b0fa0` calls `FUN_1400b5e10` once a month for each AI country, on the day of the month equal to its index modulo the month's length (the table at `DAT_141c3a5c8`), next to `FUN_1400aca80` and `FUN_1400ab710`.
- **Gate.** It is skipped when `FUN_1409d45a0` holds for the country's AI settings (+0x2458), i.e. a player changed them from the defaults.
- **The pass.** It walks the decision manager's list (`FUN_140488160`, load order) and takes the first decision that passes all of these, then stops (one a month):
  - its `potential` (+0xb0) and `allow` (+0x38) trigger lists hold;
  - its key is not on the country's list at +0xe0 (not identified; Mercator takes it as empty);
  - `FUN_140487f60` (`ai_will_do`) is at least 1. That function starts from the factor in thousandths (+0x1e0) and multiplies by each holding modifier's factor / 1000, capped at 300,000,000.
  - The decision is then run through `FUN_140488050`, the same path as the player's command (decisioncommands.cpp).
- **Mercator** loads `decisions/*.txt` `country_decisions` and runs this pass for every country but the player. Triggers it cannot decide count as not holding; decisions without `ai_will_do` are not taken.
- **Against the 1445 save (seed 3):** `the_khalifah` 37 of 37 countries, `denouncement_of_sect_practices` 48 of 49 (plus 1 extra), `enforce_religion_muslim` 49 of 51. `statue_in_restraint_of_appeals` 1 of 4: its `allow` needs the Pope's opinion below −50, which follows Mercator's opinions. Average unrest within 0.05: 296 of 665 (287); tax 539–540 (538).

## AI missions (traced, ported)

- **Where.** The AI tick calls `FUN_1400a32f0` daily; it acts when the day of the month equals the country's index modulo 15, so about twice a month.
- **The pass.** For every mission in the country's tree (+0x99f0) that `FUN_1408d4fc0` allows, it queues a complete-mission command (vtable `0x141c3a100`). `FUN_1408d4fc0` holds when:
  - the mission is not completed (`FUN_1401796c0`);
  - its required missions are completed (`FUN_1408d4e50`, the country's completed set at +0x99a0);
  - its trigger holds (`FUN_1408d4da0`).
  - There is no `ai_weight` test here; `ai_weight` only feeds the AI strategy (`FUN_140183420`). Missions that become available through this pass wait for the next one.
- **Mercator** keeps each mission's trigger and effect with the country's starting tree. It runs this pass for every country but the player, marking the missions completed (`mods` lines in the province dump list them as `mission:<key>`).
- **Against the 1445 save.** Its `completed_missions` are almost all army missions: `native_build_army_mission` 32, `build_army_mission` 12, `oceania_build_army_mission` 4; all of these need `army_size_percentage = 1`. Mercator completes them only for the 5 countries already at their force limit. In EU4 the AI recruits up to the limit in peacetime (docs/EU4_AI_TRACE.md, Recruiting), which needs the AI budget's army post and is not ported yet.
- **Open.** Dai Viet, Khmer, Kalinjar, Mewar and several African minors (Kangaba, Jenne, Wadai, Nupe) need about −0.25 tax beyond Mercator. Their cultures, cores, autonomy and control match the save. Most have church land 0 in the save.

**History privileges and DLCs (inferred).** A history `set_estate_privilege` whose `is_valid` needs an inactive DLC is not held. England's `estate_nobles_english_villeinage` (Domination) is absent from the 1445 save (6 DLCs). Its +20 nobles influence also skewed the start land split: England's nobles had 51% in Mercator against the save's 18%. Privileges now match for 649 of 665 countries (645 before) and estate land within 1 point for 1,408 of 1,557 estates (1,399 before). Only the top-level `has_dlc` of `is_valid` is checked, at import.

**Crown land bonuses** (`common/estate_crown_land`, `bonus = { range_from range_to modifier }`). The country modifier of the level the crown's share falls in is applied with the estate modifiers: below 30%, −0.1 to −0.2 tax, more autonomy and less max absolutism; from 50%, absolutism and reform progress. Mercator had none. Range ends are taken as from ≤ share < to (not traced). Tax within 2%: 524 of 665 (523).

**Estates dump.** `MERCATOR_PROVINCE_DUMP=ALL` writes `estates TAG key:loyalty:influence:land ...`; scratchpad `cmpest.py` compares them with the save. Open: HRE theocracies (Alsace, Augsburg, Mainz, Salzburg, Verden) have church 35 / nobles 23.3 in the save but 32.5 / 21.7 here after 70 days, a uniform 7% cut that looks like land Mercator's AI takes back; Dai Viet has crown land 25% in the save but 35% here.

**`uses_devotion`.** It comes from the government (a reform with `has_devotion = yes`: theocracies), not from the religion. Mercator answered it from the religion's flags, so it was always false. `seize_land`'s `ai_will_do` is 0 for a country that uses devotion and has no heir ("collision with day-1 event theocracy.1"), so Alsace, Augsburg, Mainz, Salzburg, Verden and the other heirless HRE theocracies keep their start land (church 35 / nobles 23.3), as in the save. Estate land within 1 point: 1,421 of 1,557 (1,408). Open: Münster, Trier and Würzburg did seize in the save (`recent_land_seizure`). They had an heir from the `theocracy.1` chain by then; Mercator does not run that chain before its AI pass.

**History privileges come after the land split (inferred).** The 1445 save dates history privileges 1444.11.11 (Dai Viet's `estate_nobles_command_of_the_military`). Its land fits a split without them, church 23.33 / nobles 35 / burghers 11.67, then the privilege's `land_share` 10 to the nobles from the crown, then the AI's `seize_land` on 11.12 (×15/16): 21.875 / 42.19 / 10.94, exactly as saved. Mercator counted the privileges' influence in the split and never gave their land. Now their influence comes after the split and their `land_share` is taken from the crown. Estate land within 1 point: 1,458 of 1,557 (1,421); privileges identical for 651 of 665.

## Prestige in the first days (open)

Scratchpad `cmpprestige.py` compares column 11 of the economy dump with a save's `prestige`. The same countries gain in both saves (different games and DLC sets), so the gain is deterministic:
- **+4:** Hungary, the Ottomans, England, Lithuania, France, Aragon, Genoa, Venice, Aq Qoyunlu, the Bahmanis.
- **+2:** about 40, among them Sweden, Norway, Athens, Bosnia, Croatia, Cyprus, Epirus, Naxos, Ragusa, Scotland, Poland, Burgundy, Provence, Bohemia and the Palatinate.

Also ruled out against the 1444 save: the number of rivals a country picked or is picked by, insults (no `insulted` opinions yet), the Pope's `bought_indulgence` opinions (110 Catholic countries, most of them gain nothing), ships, the estate interactions used (seize land, summon diet), and battles (the 1444 save has no active war). The +10 group of the 1445 save (37 countries: Hesse, Salzburg, Dai Viet, Ryukyu, the Tengri hordes …) is also open; only Siena's is explained, by `statue_in_restraint_of_appeals`. Ruled out: the wars that ended in history (the 15 `previous_war`s; 2 per war fits only the countries that gain nothing); alliances, guarantees, dependencies and royal marriages (no correlation); `on_startup` and `on_gain_great_power_status` (no `add_prestige`); and, earlier, friends and rivals, privileges and traditions.

Decay does not fit 5% a year either. Over two days the 1444 save already shows country-specific drops from 5 (Denmark −0.053, Albania −0.073, Serbia −0.09), and over 70 days the 1445 save's minors go 5 → 4.904 against Mercator's 4.958. Note: with `MERCATOR_CLOCK_PROFILE` 0 or 2 the economy dump shows the import state, before the startup effects (prestige 5 / −5, treasury 50), so first-days comparisons need the 70-day run.

## Gold income and the merchant republics' bonus (inferred)

Gold pays goods produced × `GOLD_MINE_SIZE` (40) × (1 − autonomy). The merchant republics' goods bonus does not count toward it. In the 1445 save Serbia, Samboja (SMB) and Pegu (PGR) get the plain 8 a year per base production, where the bonus had given them 14–20% more. Gold within 1%: 27 of 32 countries (19). The rest:
- Ming and Kong ×0.8 (a −20% goods modifier on their heathen-religion gold province, source unknown);
- Zimbabwe, Rozvi (RZW) and Gambia ×1.1;
- Bohemia ×0.6;
- Cusco ×3.5 (Inca);
- several Mesoamerican countries in the 1444 save, whose provinces have autonomy 100 there.

## Trade: outgoing splits against the save (dump)

`MERCATOR_PROVINCE_DUMP=ALL` now writes `split <node> <share per link>`, the share of a node's outgoing value along each outgoing link. The save's nodes list one `steer_power` per link: the steering fractions, all 0 when nobody steers. Scratchpad `cmpsplit.py` compares them. 32 of 77 match within 0.02 after 70 days.
- Mercator splits evenly when no merchant steers. The save shows directed splits in nodes without a steering merchant (Malacca 1 / 0, Lima 1 / 0, Patagonia 1 / 0).
- Tried: letting power that neither collects nor steers but whose home lies downstream steer along the first link toward that home. Splits fell to 25 of 77 and trade income within 5% to 202 (218), so it was not kept. What steers there in EU4 is open: perhaps steering merchants of other countries, or only some non-merchant power.

## Province trade power from history modifiers

Permanent province modifiers from history (`add_permanent_province_modifier`) add their `province_trade_power_value` and `province_trade_power_modifier` to province trade power. Mercator only counted those from modifiers gained in play, so all 49 estuary provinces lacked their +10: Hamburg 24.15 against the save's 41.65 = (0.2 × 19 + 10 + 10) × 1.75.
- Province trade power within 1%: 2,349 of 2,472 (2,303).
- Trade income within 5% after 70 days: 266 of 665 (218).
- Production within 2% falls from 469 to 464 (the merchant republics' goods bonus follows the node power shares); tax 522 (523).

Scratchpad `cmptp.py` compares the `tp=` of the unrest lines with each province's saved `trade_power`.

**Triggered modifiers' `on_activation` / `on_deactivation`** now run in the province's scope, and the effect `add_permanent_province_modifier` (which had no handler) works like `add_province_modifier`. The obsidian sources gain `MAY_active_obsidian_source` (`province_trade_power_value` 2.5), as all seven do in the 1445 save. Province trade power within 1%: 2,356 of 2,472 (2,349); trade income within 5%: 269 (266). Left: the provinces where the AI lowered autonomy (`autonomy_decreased`, not modelled) and the Mamluks' 37 provinces.

**Checked and left open (1445 save, 70 days).**
- **The AI lowering autonomy** (`autonomy_decreased`, local_unrest +10; `DECREASE_AUTONOMY_STEP` −25): 14 provinces of 10 countries (Novgorod 3, Aragon 2, Xiu 2 ...). The AI's choice is not traced.
- **Lüneburg and Dithmarschen** start with 3 regiments in both saves against Mercator's 5. Their limit computes to 7.4 / 7.3 (development + 6, Dithmarschen's grain), so EU4's must be under 5.33. Nothing in their history, reforms or relations lowers it, and the neighbouring free cities (Bremen, Hamburg: 5) match.
- **The tax cluster** (Mewar, Kalinjar, Kangaba, Jenne, Wadai, Jolof, Nupe, Pegu's neighbours MPA and PGS: about −0.25 tax beyond Mercator) is still unexplained. Religious unity's static modifier has no tax term, and crown land is between 30% and 50% for all of them.

**The tax function, traced** (`FUN_140a10480`, summed per country by `FUN_140339690`):
- Country tax = the country's modifier 0x18 (`global_tax_income`) + Σ province tax over owned provinces.
- Province tax = max(0, base tax (+0x3e4) + a whole-number capital term (country +0x9a78 → +0x1c when the province is the capital, +0x14b8) + the province's modifier 0x17) × max(0, the province's modifier 0x19 (`local_tax_modifier`, the statics city / core / culture included) + the country's 0x1a (`global_tax_modifier`)) × (1 + the city or non-city static's (+0x520 / +0x540) `local_tax_modifier` × the autonomy).
- The autonomy is clamped: max(the province's autonomy +0x428, its minimum +0x2df0), at most +0x2df4.
- Mercator has all of this except the clamp and the capital term (both 0 in the checked cases).
- The cluster above has no territories (all its provinces are in states) and no privilege with `min_autonomy`. The flat tax its numbers would imply varies from 2 to 11, so neither the clamp nor the flat term explains it.

**Territories at the start.** A province outside its owner's states gets the static `territory_core` / `territory_non_core`, whose `min_local_autonomy` 90 the tax function's clamp applies. Mercator's start (`preview_start_institutions`) makes every owned area a state, and that is right: by the countries' own `num_of_provinces_in_states`, the 1445 save has no territories at all, and the 1444 save has only Lithuania's 11 (its 100-autonomy provinces there). An earlier count of 52 territories came from a parse of `map_area_data` that only matched area keys ending in `_area`, missing areas such as `basque_country` and `northern_norway`.

## Governing capacity used: the merchant republic modifier (inferred)

`merchant_republic_mechanics_modifier` (`state_governing_cost` +0.25) applies to every country whose reforms have `can_form_trade_league` (`plutocratic_reform`, `veche_republic`, `merchants_reform` ...), not only `is_merchant_republic`. In the 1445 save (6 DLCs) many Asian monarchies were moved to `plutocratic_reform` at the start, and their capital states cost 0.25 × development (Lan Na 55 × 0.25 = 13.75, Pegu 47 → 11.75, Samboja 31 → 7.75). Novgorod's veche and Vijayanagar, Ayutthaya, Khmer and Lan Xang were about 30% low here. `MERCATOR_PROVINCE_DUMP=ALL` writes `gov TAG used capacity reforms...`; scratchpad `cmpgov.py` compares it with the save's `used_governing_capacity`. Within 1%: 664 of 665 (601); the last is Waikato (4 against 0.04).

## Start army composition and placement (2026-12-15, partly traced)

Composition (FUN_1403771b0, implemented): regiments = STARTING_ARMY_SIZE x the land force limit. The cavalry share is
infantry cost / (infantry + cavalry cost). With an artillery type, artillery takes the next 100 thousandths. Without
an infantry type, the infantry share goes to cavalry: Anbennar's centaurs raise only cavalry (Harbor #463). A
regiment whose type the country lacks is not created. Each created regiment counts 400 toward the manpower draw.
Each regiment's home comes from the linked list at country +0x14b0 -> +0x338, taken in turn and wrapping.

Grouping and placement (FUN_1403763a0; implemented 2026-12-15 in generate_preview_armies, once the province graph
exists):
- Nothing happens below 1 regiment. The army size cap FUN_1403ed2f0 is 15 x (1 + country +0x2440 -> +0x8c) x
  (1 + min(50, modifier at +0xd18) / 100). The armies needed number regiments / cap, rounded up.
- The first army goes to the capital (+0x14b8) when the capital's owner is the country. Otherwise it goes to the first
  owned province (+0x1348), and with none, nothing is placed. Its weight is the capital block's capacity (below).
  The supply sum starts at the capital's supply limit.
- Blocks are the country's controller areas (+0x13d8, written by FUN_14019b340 "SetControllerArea": contiguous
  controlled provinces), in list order. They are visited until there are enough armies and the supply sum covers
  the regiments.
- A block takes part when it has more than 5 provinces, or when FUN_14019c850 holds: one of its provinces borders a
  country that has this country in its +0x1548 list, or a REB/PIR/NAT side is involved (neighbour or self). The
  +0x1548 list is taken to be the countries at war with it (not traced).
- A taking-part block gets count / 8 armies (at least 1), one fewer for the capital's block (+0x14b0 -> +0x338).
- Each army goes to FUN_140375de0's pick among the block's provinces not yet used (the capital counts as used), the
  highest score:
  - supply limit (FUN_1409fbce0, the TERRAIN_COLON tooltip) + 2000 x fort level (+0x2de0) + 1000;
  - x 1.5 when the province's +0x468 tag (taken to be the controller) is not the country;
  - + 10000 per non-sea neighbour (adjacency type != 3) whose owner is another country that has this country in its
    +0x1548 list, or when a REB/PIR/NAT side is involved.
  The army's weight is the block's summed base tax (province +0x3e4, "SetBaseTax"), plus at the capital a value from
  the country object at +0x9a78 (+0x1c, unidentified), / 1000. It also adds the pick's supply limit when the block
  borders a hostile country. The weight is divided by 10 when the picked province has no state (+0x2e0, "SetState":
  a territory).
- After each army the supply sum grows by its province's supply limit. A block also stops after one army when
  regiments / the number of controller areas < 10. +0x13e8 is that count: FUN_14019b340 and FUN_140302d80 write it
  with the +0x13d8 list, and FUN_140302e10 decrements it when an area is removed.
- Armies still missing are added in the capital's block in the same way.
- Regiments are then shared out (lines 350-560 of the decompile). Each army, in placement order, gets weight x
  regiments / total weight, at most its location's supply limit and at least 1. It takes artillery while under the
  artillery share, then cavalry while under the cavalry share, then infantry. When all three lists are empty it creates
  a new regiment of the first type the country has. Regiments left after every army go to the country's first army
  (country +0xd18).

Still unidentified: the block list's order, the +0x1548 list (taken to be countries at war), and the
capital value at +0x9a78.

Mercator's assumptions:
- areas are ordered by their lowest province, and a tie keeps the lowest province;
- hostile means at war with the country, or REB/PIR/NAT;
- the capital value is 0, and the army size cap is 15;
- fort level is 2 per fort building tier, plus 1 at the capital (province fort_level modifiers are not counted);
- regiment homes still go in descending base manpower.

Against England1444_11_13 (MERCATOR_START_ARMY_DUMP) the save's army locations matched rose from 672 to 683 of 708.
In countries with several armies they rose from 44 to 55 of 79 (France: Paris 14 and Narbonne 12, against 14 and 11).
Remaining misses are 1-2 regiment stacks in the save, neighbouring provinces, and Morocco's two armies of 7, where
Mercator's capital supply covers all 15 regiments.

## Army tradition: maintained forts, and rulers' skills in upper case

**`maintained_forts`** (traced: `FUN_140933b90` / `FUN_1403eca90`; `FORT_PER_DEV_RATIO` 50) is a static scaled by min(1, 50 × Σ over owned, unmothballed fort provinces of min(1, fort level / the country's highest) / total development). It gives `army_tradition` +1 a year and `nobles_loyalty_modifier_forts` +0.1. Mercator had no such term, so army tradition only decayed: the 1445 save has Hungary 5 → 5.29 and Denmark 9 → 9.23. The country's highest level is taken from its own forts (eu4.exe: country +0x2020).

**Upper-case skills.** 900-odd country histories write `ADM =` / `DIP =` / `MIL =` (Orissa, Vijayanagar, the Bahmanis, Malwa, Mer ...), which the pinned SDK's record does not read, leaving those rulers at 0. Mercator now reads the last `monarch`'s skills from its own history replay without regard to case (heirs' too). Orissa's start army tradition becomes 5 + 2 × 6 = 17, as saved.

Army tradition within 2% after 70 days: 517 of 664 (406 before both). The rest include North American natives that have 5 + 2 × skill in the 1444 save but about 5 in the 1445 save.

**History privileges' modifiers.** The history's estate privileges now also apply their benefits, penalties and max_absolutism at import (they had only their influence and land). Poland's `estate_nobles_golden_liberty` gives `global_manpower_modifier` +0.33, so its max manpower is 26.5k as in the 1445 save (19.7k before).

**Max sailors** (`CalcMaxSailors`, `FUN_14034dea0`, country.cpp): the sum of the provinces' sailors (`FUN_140a0c6d0`) + `global_sailors` (modifier 0x32), rounded down to thousands (at least 100,000 with country +0x1c70).
- Within 1% after 70 days: 610 of 664.
- The largest gaps are a flat 2,000: Makassar, Maguindanao, Sunda, Kochi, MPA, TAU, YOR, Novgorod and Genoa (Venice and Ming more). These are the leaders of trade leagues the AI formed in those 70 days (the save's `trade_league` blocks: MPA + BPR, MKS + BLI, YOR + KLH, KOC + MAD, MGD + MNA, SUN + BLM …), whose static `scaled_trade_league_leader` gives `global_sailors` 1,000 per scale.
- AI trade-league formation is still not ported (see the AI trade leagues section).
- The 2.01 corruption of about 37 countries in the save is event-driven.

**Great power score: tributaries do not count** (inferred). `GREAT_POWER_SUBJECT_CONTRIBUTION` (0.5) of a subject's development is added for subjects other than `tributary_state`. The 1445 save has Ming at 1,102 (its own development) where its tributaries' half gave 1,555; Majapahit and Ava likewise. `MERCATOR_PROVINCE_DUMP=ALL` writes `gp TAG score`; scratchpad `cmpgp.py` compares it with the save's `great_power_score`. Within 1%: 549 of 558 (546). The rest come from subjects gained in those 70 days (Lower Bavaria's union over Ingolstadt, Delhi's subject).

## Horde unity needs The Cossacks; start navy tradition

**Horde unity** replaces legitimacy only with The Cossacks. The game's script gives `add_horde_unity` only under `has_dlc = "The Cossacks"` and `has_reform = steppe_horde` (else stability; steppe_flavor.txt). The 1445 save (6 DLCs, no Cossacks) has its hordes at legitimacy 100 and horde unity 0; the 1444 save (21 DLCs) the reverse. `preview_uses_horde_unity` now checks both at import and in the monthly updates and triggers.

**Start army and navy tradition (traced 2026-12-09, country start `FUN_1402e64f0`, thousandths, literals 0.05, 0.02 and 1.25 read from the exe).** Army = 50 + 20 × the ruler's military skill. Navy = r × (50 + 20 × the diplomatic skill) / 1000, with r = min(1000, 3 × ports × 1000 / provinces). At war both × 1250 / 1000. Then × 100. The earlier inferred rule (coastal ? 5 + 2 × DIP : 0) missed the port share. Countries without a history ruler get a random one in EU4, so those differ by dice.

`MERCATOR_PROVINCE_DUMP=ALL` writes `vals TAG key=value ...` (mercantilism, republican tradition, devotion, horde unity, meritocracy, absolutism, navy tradition, papal influence, piety, church power, army professionalism); scratchpad `cmpvals.py` compares it with the save.

| Value (within 2% after 70 days) | Before | After |
|---|---|---|
| Navy tradition | 383 | 593 |
| Horde unity | 648 | 664 of 664 |
| Legitimacy | 640 | 656 |

**Army professionalism** needs Cradle of Civilization: the game's events gate it behind that DLC 31 times, and history's `add_army_professionalism` (Castile, the Ottomans: 0.1 in the 1444 save) is 0 in the 1445 save without it. Within 2%: 664 of 664 (652).

**Papal influence** now accrues monthly for Catholics: (`YEARLY_PAPAL_INFLUENCE_CATHOLIC` 0.5 + `YEARLY_PAPAL_INFLUENCE_PER_CARDINAL` 0.5 × cardinals + the `papal_influence` modifier) / 12, within 0 and `MAX_PAPAL_INFLUENCE` 200. Open: the saves have Sweden at 0.092 two days in and 0.23 at 70 days, which fits about 0.046 per update with two updates at the start, while Mercator has 0.083 after 70 days.

Left: piety and devotion's drift.

Note for test runs: ctest inherits the shell's `MERCATOR_*` variables, so the GPU tests fail when run from a shell with `MERCATOR_CLOCK_PROFILE` set.

## Correction: compare the 1445 save at 83 days

The France 1445.2.2 save is 83 days after 1444.11.11, not "about 70". Runs with `MERCATOR_CLOCK_PROFILE=70` stopped at 1445.1.20, before the 1 February monthly update, so every monthly value was one update behind. At 83 days:

| Measure | At 70 days | At 83 days |
|---|---|---|
| Prestige exact | 25 | 448 of 665 |
| Production within 2% | 464 | 481 |
| Tax within 2% | 522 | 515 |
| Trade within 5% | 269 | 256 |
| Merchants (same node and role) | 864 | 869 of 1,062 |
| Army tradition within 2% | 517 | 518 |
| Used governing capacity | 664 | 662 |
| Estate land within 1 | 1,458 | 1,455 |

Most "first-days prestige" gaps were this offset. What remains is the fixed +2/+4 for the countries listed above.

**The setup update.** eu4.exe's game setup (`FUN_14075d690`) calls the per-country `MonthlyUpdateSerial` (`FUN_1402f36c0`) once for every country before the first day (and `FUN_140481f90` twice, behind a flag). Running Mercator's government month once at setup brings papal influence closer (0.167 against the save's 0.23) but army tradition further (512 against 518), so it is not kept. The saves' papal influence (0.092 two days in) fits two early updates.

**Fix: the start armies' second raise kept the history's prestige.** `generate_preview_armies` also sets the start prestige (±5), treasury and monarch power. Raising the armies again after the history effects had wiped the history's `add_prestige` (Ming's +45), so Ming stood at −5. The re-raise now keeps those three values; Ming starts at 50 as in both saves. Ming's remaining −10 at 83 days is the random event 731 ("Naval Research Wrong", option B), which EU4's game did not roll. Austria (26.9), the Papal State (25.1) and the Timurids (19.7) have their start prestige from something not yet found: their histories have no `add_prestige`, and `on_startup` gives none.



## Trade goods for `unknown` provinces: missing triggers

Provinces whose history sets `trade_goods = unknown` get a good at the start, drawn with each good's `chance` weights (`preview_assign_unknown_goods`). A modifier whose condition Mercator could not decide was skipped, so several factor-0 exclusions never applied. The result was cocoa, gems, cloth and salt on the Great Plains, where EU4 gives fur and livestock.

The triggers added:
- `is_random_new_world`: always off (Random New World is not supported).
- `has_winter = mild_winter / normal_winter / severe_winter`: the province's map/climate.txt winter zone (1, 2, 3).
- `development_discounting_tribal = N`: province development at least N. The tribal-land discount is not modelled. Cloth, glass and paper need 18.

Against the 1445 save's 39 owned provinces that started unknown, Mercator now matches 27 (20 before). EU4 rolls these per game: the 1444 and 1445 saves agree on only 26 of 39. Production within 2% rose from 465 to 474.


## Religious unity and rooting out corruption

**Religious unity** is the share of a country's development in its state religion, plus the `religious_unity` modifier, kept between 0 and 1. In the 1445 save it matches for 610 of 651 countries. Bengal, the Bahmanis and Delhi stand at 0.5 (a share of 0 + the Indian sultanate's 0.5); the Ottomans at 0.742 (0.512 + 0.25). This is inferred from the saves; the engine code is not traced.

The static `inverse_religious_unity` now applies × (1 − unity). It gives global_unrest +3, yearly_corruption +0.1 and stability_cost_modifier +1, among others. Mercator had not applied it at all.

**The AI roots out corruption** through the budget's corruption post; see "The AI's corruption post" below (2026-12-05), which replaced the earlier approximation.

Against the 1445 save:
- spenders: 104 against the save's 116;
- spending: 41.0 ducats against 24.6. Spending every month against the yearly gain cost 58.1, three times the save for the same countries, so the "only above 0" condition is inferred;
- corruption within 0.01: 599 of 665 (573 before);
- average unrest within 0.05: 309 (301 before).


## What is left of the tax and production misses: random start rolls

Rebuilding EU4's tax and production from the 1445 save's own values (base tax and production, autonomy, prices) shows the remaining misses come in exact 10% steps. These are ruler personalities, which EU4 rolls per game at the start.
- **Tax.** Lüneburg, Pattala and others pay exactly base × 1.0 against Mercator's 1.1. Their rulers are `greedy_personality` (global_tax_modifier −0.1).
- **Production.** Crimea, Ghoraghat, Tyo and Rifu produce exactly raw goods × 1.02 × 1.1. Their rulers are `industrious_personality` (global_trade_goods_size_modifier +0.1); `midas_touched` and `merchant_basileus` are the other two that matter.
- **Scale.** 38 of the 128 tax misses and 36 of the 189 production misses have a tax- or production-relevant personality in the save that Mercator's own roll does not reproduce.

So a large share of the remaining misses is per-game randomness: personalities, random events, and the start's goods for `unknown` provinces. Mercator cannot match one saved game's rolls. Measuring rule parity beyond this needs either a second reference save from the same start (to measure the noise floor) or a comparison mode that copies the save's random start rolls.


## Ledger slots outside 10% of the 1445 save (83 days, seed 3): the open gaps

Inside 10%: tax, production, trade, gold, loans, state, army, fleet and fort upkeep, and advisor hiring. The slots outside, each with its known cause. Mercator's figures are the 2026-12-06 run with AI recruiting ported (no replayed recruits), seed 3:

| Slot | Save | Mercator | Cause |
|---|---|---|---|
| income 5 / expense 21, vassal payments | 73.7 | 88.1 | Liberty desire is not modelled: five subjects pay nothing in the save (Syria, Transoxiana, Khalkha, Sirhind, Gondwana). |
| income 9, loans (debasing) | 336.0 | 354.4 (2026-12-06, inside 10%) | Advisor hires replayed from the save now wait until the treasury covers the price, as the AI's own hiring does; this removed Ming's bank loan. Earlier: comparison runs now let only the save's 38 debasers debase (`debase TAG`; the non-embezzler test is not identified), which removed Muscovy, Mali and Gujarat (194 ducats). The rest is Ming's bank loan (562): Ming pays 10% more for advisors than in the save (176 vs 158.4) and its treasury goes negative. Trading-in bonuses are now modelled (see "Trading in" a good), but Ming's 10% is still not explained. |
| income 11 / expense 19, events | 411.3 / 48.9 | 230.2 / 58.7 (2026-12-06) | Random events, rolled per game; comparison runs replay only the save's event modifiers (`eventmod`), not the events' money. |
| income 12, spoils of war | 57.5 | 0.0 | Peace deals during play (Castile, Tunis, Knights) are not modelled for the AI. |
| expense 0, advisor salaries | 293.2 | 406.9 | The comparison window: the save's rolling table lacks February's salaries, which Mercator books. 54 of the 69 paying countries pay exactly 2/3 of Mercator's (two months of three); all of them hired in mid-November 1444 (see "Comparison runs replay the save's advisor hires"). |
| expense 10, missionaries | 9.0 | 22.3 | The AI often avoids the capital, unexplained; the budget is calibrated. |
| expense 11 / 12, raising armies and fleets | 2,190.5 / 50.0 | 2,782.6 / 0.0 (2026-12-06, ported AI) | The comparison window: the save's rolling table holds no construction begun in 1445 (488.5 / 90.0 ducats of them), which Mercator books. With them the save's raising total is 2,679.0, within 4% of the ported AI's (154 of the save's 189 recruiters recruit; see "Militarising and the army cap" in EU4_AI_TRACE.md). Fleets: the ported AI builds none; the AI's ship building is not ported (3 countries in the save). |
| expense 23, supporting loyalists | 0.9 | 0.0 | One country; not modelled. |
| expense 27, rooting out corruption | 24.6 | 2.6 (2026-12-05) | The post is ported, except its minimum. The save's spending at near-zero corruption is open. |

**Phase 2 (2026-12-07), the slots touched: before (871bd25) / after (7f44cf4 and later, run Y8), seed 3.**

| Slot | Save | Before | After | What changed |
|---|---|---|---|---|
| income 5 / expense 21, vassal payments | 73.7 / 73.8 | 88.1 | 79.7 / 79.7 (+8.1%) | A subject at 50+ liberty desire pays nothing. Liberty desire is computed monthly (see "Liberty desire computed"); with the saves' values replayed it was 68.0 (-7.7%). |
| expense 10, missionaries | 9.0 | 22.3 (rolling table 11.2) | 22.3 (rolling table 11.2) | The comparison window: the 14 countries that convert the save's own province pay exactly twice the save's in the cumulative ledger (BOH 0.667 / 0.334, QAR, QOM, ZAN ...), one month's booking the save's rolling table does not hold, as with advisor salaries. Against the rolling table (`LEDGER=yearledger`), 11.2 / 9.0: within 25%. The rest is the choice of province (Mercator's x10 for the capital: Jaunpur, Bengal, Malwa) and of sender. |
| expense 11, raising armies | 2,190.5 | 2,782.6 (263 recruiters, 154 of the save's) | 2,792.6 (265, 156) | The war list for militarising traced (`FUN_140503e70`): allies plus the Emperor for HRE members, replacing the inferred border rule. |
| expense 12, building fleets | 50.0 | 0.0 | 0.0 | The purchase traced (`FUN_140169d70`, `FUN_140180550`); it needs the navy post at twice the fleet's upkeep, which needs the allocator. Not ported. |
| expense 27, rooting out corruption | 24.6 | 2.6 | 2.6 | The post's minimum traced: 0 for the AI at low corruption; the spending comes from the allocation (+0x828). Not ported. |

The ledger's rolling table (`yearledger`, see "EU4's rolling ledger") gives the same totals for these slots within the start bookings.


## Ruler personalities' modifiers, and a comparison mode for random rolls

**The ruler's personalities now give their country modifiers.** They come from common/ruler_personalities: the top-level numbers, less the AI weights (`*_acceptance`, `*_multiplier`, `*_desire`, `gift_chance`, `nation_designer_cost`, `other_ai_*`). Mercator had rolled personalities only for triggers. Heir and consort personalities are not applied: whether their modifiers count is not established.

**`MERCATOR_ROLLS_FILE`** (comparison runs only) gives each ruler the personalities a reference save holds, in place of Mercator's random roll. `tools/eu4_parity/rolls_France1445_02_02.txt` holds the 1445 save's 726 rulers.

83-day France run, seed 3:

| | Tax within 2% | Production within 2% | Unrest within 0.05 | Treasury within 1 |
|---|---|---|---|---|
| before | 537 | 474 | 309 | 164 |
| personalities applied, own roll | 530 | 470 | 295 | 169 |
| personalities applied, the save's roll | 570 | 495 | 321 | 171 |

The plain run falls because Mercator's own random personalities now change tax, production and unrest, differently from the save's. With the save's personalities, all four measures rise. The plain run's measures therefore partly count one game's dice; the comparison mode measures the rules.

**Advisor pools in the rolls file (2026-12-05).** EU4 rolls each country's advisor pool at the start: 6,076 of the 1445 save's 6,095 advisors are dated 1444.11.11 in province history, and only 19 appeared in play. The pool decides which advisors the AI can hire, so it is per-game randomness like the personalities. Treasurers alone (+10% tax) differed in 28 countries.

- `tools/eu4_parity/rolls_advisors.py <save>` writes `advisor TAG type skill since female appear` lines: every advisor in a country's pool (`active_advisors`) or seat at the save's date, with its own date (`since`) and creation date (`appear`). The 1445 save's lines are in the rolls file.
- A country with such lines takes its pool from them (each on its appear date) in place of Mercator's roll and of history/advisors (`preview_fill_advisor_pools`, `preview_place_historical_advisors`). Advisors hired in play are in the lines too, since each came from the pool.

83-day France run, seed 3, comparison mode (current rules):

| | Same advisors as the save | Tax within 2% | Production within 2% | Unrest within 0.05 | Treasury within 1 |
|---|---|---|---|---|---|
| personalities only | 573 | 572 | 496 | 331 | 272 |
| + the save's advisor pools | 594 | 576 | 499 | 329 | 277 |

The 71 countries still different hire differently from the same pool: 26 small countries hire one advisor where the save hires none, and about 23 mid-size ones hire one fewer. Both point at the advisor budget post B, which Mercator approximates (the budget allocation is not ported; docs/EU4_AI_TRACE.md).


## The start month is booked twice

In the 1445 save, a country's treasury less its rolling tables (`lastyearincome` − `lastyearexpense`) exceeds Mercator's by exactly the last month's net: median 1.000 × the last month's income less expenses, interquartile 1.000–1.000.

The 1444 save two days in shows the same thing directly: every ledger slot holds twice its monthly table. EU4 books the start month twice. The rolling tables hold both start bookings plus December and January, but not yet February.

Mercator now credits the second start booking (with trade at 2×, as the first) to the treasury only. Its own ledger, which holds February, stays like for like with the save's tables.

Treasury within 1 ducat:
- plain run: 169 → 255 of 665;
- with the save's ruler personalities: 171 → 257;
- with the second booking's trade at 1×: 222.


## Open lead: legitimacy drops in play

In the 1445 save, about 200 monarchies hold legitimacy below 100 by near-whole amounts: Sweden 95.0, Croatia 97.0, Denmark 95.021, England 94.477. Mercator keeps them at 100.

The drop shifts every province's unrest through the legitimacy static (−4 unrest and +2 tolerance × (legitimacy − 50) / 100). Mafilau, Kachar and Aceh are 0.12 off for exactly that reason.

The drops go with royal marriages made during play:
- 2-point drops: 57 countries, all with a new marriage;
- 3-point drops: 50 of 51;
- but 154 countries with new marriages did not drop.

**Cause found: the marriage itself.** Forming a royal marriage costs a country FORM_MARRIAGE_HIGHER_PRESTIGE (−2) legitimacy when it has more prestige than the partner, and FORM_MARRIAGE_HIGHER_LEGITIMACY (−3) when it has more legitimacy. That gives the save's drops of 2, 3 and 5, and 4 and 6 for two marriages. Countries that married without dropping were the lower party on both counts.

EU4's AI formed 230 royal marriages in the 83 days; Mercator's forms none. Porting the legitimacy cost needs the AI's royal marriages first: who proposes to whom. The save's AI `befriend` lists hold the partner for 164 of the 230 (71%), at every rank from first to eighth, and Mercator has no AI attitudes to build such lists. Not ported.

## The start's merchants are placed at once (2026-12-05)

- **What showed it.** The southern HRE minors in the Wien node (Passau, Salzburg, Regensburg, Würzburg, Memmingen ...) produce × 1.044 in the 1445 save and × 1.012 in Mercator. The gap is the merchant-republic goods bonus: 0.5 × Venice's share of Wien's power, 73.9 of 830 in the save. Venice's power there carries its steering merchant's caravan power (50). In Mercator, Venice had no merchant at the start, and its Wien merchant arrived after the 1 February payment.
- **The 1444 save, two days in.** 662 countries already have 797 merchants placed. Venice's are in Wien and Ragusa, Ming's in Xi'an and Hangzhou: 4–8 days' travel by MERCHANT_SPEED, so they cannot have travelled. Another 245 merchants are still travelling (`envoy` `action=1`). Mercator had none placed at day 2.
- **Rule (inferred, not traced).** At the start each AI country runs the merchant evaluation once and its pick is in place at once; the rest are sent by the regular evaluation, with travel. Placing all merchants at once over-places (1024 against 797; 633 matching).
- **Effect (83 days, seed 3, comparison mode).**

  | Measure | Before | After |
  |---|---|---|
  | Day-2 placements matching the 1444 save | 0 of 797 | 444 |
  | 1445 merchants, same node and role | 870 of 1062 | 885 |
  | Production within 2% | 499 of 663 | 513 |
  | Treasury within 1 | 288 of 665 | 283 |
  | Ledger trade (save 1830.5) | 1873.9 | 1951.8 |

- **Open.** Trade income is now 6.6% over the save. The treasury losses are mostly ±1 boundary cases (Pskov, Yaroslavl, Gujarat). Which merchants EU4 places at once, and why 318 countries leave their second merchant idle, needs the start routine traced.

## Prestige in fixed point, two setup updates and the rivals' power projection (2026-12-05)

- **The arithmetic.** Each monthly prestige change, (yearly `prestige` − prestige × `prestige_decay`) / 12, is cut towards 0 to 0.001 (EU4's fixed-point values). EU4 runs two updates before the first day. From 5: −0.020, −0.020 gives the 1444 save's 4.960, and three month ends give the 1445 save's 4.900. Below 0: −4.960 and −4.958. Mercator ran three updates with no cut and ended every such country at 4.938, so royal marriages between them never found a "higher prestige" side.
- **Power projection.** The static `power_projection` (prestige +0.5, legitimacy +0.5, global_trade_power +0.2 ... at 100) applies × the power projection / 100. The projection is the sum of the entries rounded to a whole number (`current_power_projection`). At projection 2 the second step is −0.019, which gives 4.961: all 495 countries of the 1444 save at 4.960 / 4.961 / −4.960 / −4.958 fit.
- **`has_rival` (inferred, not traced).** It appears at 1 with the first rival and gains n / 12 per monthly update for n rivals, cut to 0.001.
  - Two updates in: 1.166, 1.332 and 1.5 for 1, 2 and 3 rivals.
  - Five updates (1445 save): 1.415, 1.830 and 2.25.
  - A second rival chosen 1444.12.10 gives 1.581.
- **Rivals.** Mercator's AI does not choose rivals. Comparison runs read the save's rival lists (`rival A B date` in the rolls file, 1,122 lines, written by `tools/eu4_parity/rolls_options.py`).
- **Effect (83 days, seed 3, comparison mode).**

  | Measure | Before | After |
  |---|---|---|
  | Prestige exact to 0.001 | 1 of 665 | 441 |
  | Legitimacy exact | 508 | 522 |
  | Average unrest within 0.05 | 344 | 348 |
  | Production within 2% | 513 | 514 |

  On the plain run, prestige exact is 230 (the rivals are missing).
- **Open.** The +2, +5 and +10 prestige groups are still unexplained: Hesse, Salzburg, Dai Viet, Baden's +5 before its marriage. They leave 46 countries 2 legitimacy high.

## Religious unity counts tolerated heresies and the syncretic faith (2026-12-05)

- **Rule (inferred from the 1445 save's `religious_unity`).** A province counts toward unity when its religion is the state religion, the country's syncretic (secondary) religion, or a heresy the country tolerates (heretic tolerance above 0, from base values, religion and traditions).
- **Evidence.**
  - Bosnia, Athens, Naxos and Cyprus, with Orthodox provinces and heretic tolerance 2, hold 1.0.
  - So do the Tengri hordes whose provinces are of their syncretic Confucian or Vajrayana faith.
  - 615 of 651 countries fit, against 610 with the state religion alone.
- **Open.** Venice, Hungary, Poland, Lithuania and Albania hold 1.0 with Orthodox provinces and negative heretic tolerance.
- **Effect (83 days, seed 3, comparison mode).**

  | Measure | Before | After |
  |---|---|---|
  | Average unrest within 0.05 | 348 | 352 |
  | Treasury within 1 | 283 | 285 |

## Same-culture-group provinces have no culture unrest (2026-12-05)

- **Rule.** A province whose culture is in the owner's culture group, but not accepted, takes the `same_culture_group` static: tax, manpower and sailors only. It does not take `non_accepted_culture`'s `local_unrest` +2. Mercator's tax already used the same-group term. The unrest had used +2.
- **Evidence (1445 save).** Guelders' Flemish province, and Mainz's and Thuringia's Franconian ones, made those countries exactly 1 too high on average unrest.
- **Effect (83 days, seed 3).** 27 countries gained, none lost.

  | Run | Average unrest within 0.05, before | After |
  |---|---|---|
  | Comparison mode | 353 | 379 |
  | Plain run | 294 | 314 |

- **Random events.** Of the remaining 286 unrest misses, 16 come from event modifiers fired in one game and not the other, such as `obscurantism` (+2) and `the_statue_in_restraint_of_appeals`.

## Seize-land unrest (spawn_rebels_seize_land_switch) and the theocracy.1 lottery

Script, not exe: seize_land (common/estate_crown_land/00_interactions.txt) runs `spawn_rebels_seize_land_switch` when
some estate is below 30 loyalty after the -20 and every estate has influence >= 1. The switch is
`seize_land_effect = { scale = num_of_owned_areas / 10 + 1 }` (01_scripted_effects_for_estates.txt), run natively in
preview_run_effect since its triggers (area_for_scope_province, highest_supply_limit_in_area, variables) are not in the
interpreter:
- `scale` passes. Each picks a random owned province that is in the capital area or a state core and lies in an area
  not yet seized, with the highest supply limit in its area.
- After the first pass, while a candidate exists, the pick must also be off the capital and in an area bordering a
  seized province.
- Every ROOT province of that area is flagged. One without `has_estate_unrest_flag` gets
  `estate_land_seized` 10, kept as base unrest, which decays to 9.751 by 1445.02.02, and gets the flag.
- Rebels (spawn_rebels_from_unhappy_estate) are not modelled.
- Inferred: highest_supply_limit_in_area is compared among ROOT's own provinces of the area. Compared against every
  province of the area, Trier, Liege and Utrecht had no candidate, yet the save seizes there.

theocracy.1's option j ("Let the Lottery decide!", index 9) sets the same theo_*_flag as the direct options, from a
random_list, with +5 devotion and no estate loyalty change. rolls_options.py now emits 9 for a Merchant's Son whose
save burghers are not 15 above the church. This affects only WBG: church 31.3, burghers 30.7, and no
seize_land_effect_variable, so no seizure unrest.

Before/after, 83-day France1445_02_02 seed 3, comparison mode:

| Metric | Before | After |
|---|---|---|
| Unrest | 379 | 382 |
| Tax | 579 | 580 |
| Treasury | 285 | 286 |

The plain run's unrest goes from 314 to 315.

| Country | Before | After |
|---|---|---|
| MUN | -9.7 | 0.05 |
| TRI | -9.7 | 0.07 |
| WBG | +6.4 | 0.0 |

Still off, because the random area pick differs from the save's:
- UTR (-1.26): the save seized Oversticht, ours Utrecht.
- AJU (-2.8).

## No tributaries without Mandate of Heaven (2026-12-05)

`tributary_state`'s `is_potential_overlord` (common/subject_types/00_subject_types.txt) needs `has_dlc = "Mandate of
Heaven"`, except under the Ottomans' `forced_tributary_state` flag. The France 1445 game runs without it:
- Its save lists none of the 29 tributary_state dependencies that the England 1444 save, run with the DLC, has from
  history: Ming 16, Ava 9, Majapahit 4.
- 18 of those 29 countries hold the independent start prestige (+4.9), where the 1444 save has them at the subjects'
  −5.

Mercator now drops the history's tributary_state relations at import when the DLC is off. The point at which EU4 drops
them is inferred, not traced.

Seed 3, comparison mode (the plain run replays no marriages, and its unrest stays 315):

| Metric | Before | After |
|---|---|---|
| Unrest | 382 | 391 |
| Prestige exact | 441 | 451 |
| Legitimacy exact | 522 | 528 |

The legitimacy and unrest gains come through the royal marriage cost, via prestige.

Open:
- Ming's six large ex-tributaries (Korea, Dai Viet, Ayutthaya, Champa, Lan Xang, Khmer) are at −4.9 in the save, 9.8
  below Mercator's +4.9. Nothing in their flags, history or opinions sets them apart from the small ones.
- Ava (−16.0) and its ex-tributaries Kale (+9.8), Bhamo (+7.8), Mong Kawng (+6.9), Taungu (−2.0) and Manipur (0) look
  like battle prestige.

Also found: the +9.8 prestige misses of Saluzzo, Benin, Karagwe, Awadh and others are random events 730/733 option B
(−10 prestige), which Mercator's dice roll and EU4's did not. That is dice, not a rule.

## Open lead: merchant trade range and the Great Lakes production (2026-12-05)

Great Lakes and Siberian tribal kingdoms (Rwanda, Buha, Buganda, Nkore …) have exact tax but production 2–4% high.
- Nkore (one province, base production 3, grain) gives 0.130 a month here against the save's 0.126. Its trade value
  shows the extra is goods produced: +3.9% from the merchant-republic goods bonus.
- Mercator sends the Swahili merchant republics' second merchants (Mombasa, Malindi, Pate, Zanzibar) to steer in
  african_great_lakes. The save has Mombasa, Malindi and Pate steering in gulf_of_aden and Zanzibar in zambezi.

Our range test (`in_range`) rules gulf_of_aden out: its location, Qamr Bay, is 320–400 map pixels from them, and the
range at diplomatic tech 3 is 210.

The save's own placements reach well past that. Of its 469 merchants in nodes where the country owns no province:
- distance to the node's location: median 144, 95th percentile 355, max 444;
- distance to the node's nearest province: median 74, 95th percentile 253, max 437.

Widening the range made things worse, every time:

| Change | Merchants placed (save 1062) | Same node as save | Production |
|---|---|---|---|
| Current rule | 1038 | 887 | 514 |
| Range × 1.5 | 1179 | 836 | 497 |
| Range × 2 | 1231 | 802 | 488 |
| Nearest node province | 1220 | 817 | 512 |

The extra merchants go to second merchants that the save leaves idle, such as the North American natives' in rio_grande
and mississippi. So EU4 must have another restriction on sending that is not yet traced.

**Traced: a merchant needs the node discovered (2026-12-05).**
- The sendable test (FUN_1401be790) first calls FUN_1403532c0(country, the node's location province, 0, 1, 0, 0).
  Province struct 0x2e10, so the "node" it tests is the province at its `location`.
- That fails with TRADER_NOT_DISCOVERED unless the country is set in the province's discovered bits (+0x5e0). This
  happens before the range test (FUN_1403520d0, TRADER_IN_RANGE).
- Mercator now requires the location to be discovered by the country: the history's `discovered_by` names its tag or
  technology group, or the country owns the province. Discovery during play is not modelled.

The range itself (FUN_1403526b0):
- The home node is always in range; otherwise it measures from the country's owned provinces, and its subjects'
  under a flag.
- Each distance is min(FUN_1402d2520 province distance, straight line to the location) × 1000 + 0.5
  (DAT_141dc1938 = 1000.0, DAT_141d99d94 = 0.5), divided by (1000 + a bonus, 0 here).

Results:

| Metric | Before | After |
|---|---|---|
| Production, seed 3 comparison | 514 | 527 |
| Production, plain run | 482 | 495 |
| Merchants on the save's node | 887 | 889 |
| Treasury within 1 | 286 | 284 |

The Swahili cities' gulf_of_aden merchants (above) remain open: the location distance, 320–400 px, still exceeds
their range.

## Trade power transfers made in play, and their givers' goods bonus (2026-12-05)

The 1445 save has 15 `transfer_trade_power` deals dated after the start (diplomacy block: first = giver, second =
receiver, amount 0.5, is_enforced=yes). Nine of the givers (BLM to SUN, MNA to MGD, BLI to MKS, MAD to KOC, MAB to VIJ,
SDY to TAU, MPH to AYU, KLH to YOR, BPR to MPA) produced 11-24% fewer goods in Mercator than in the save.
Their country blocks differ from their neighbours' only in `transfer_trade_power_to`.

- Comparison runs now replay them: `transfer A B date` lines in the rolls file (tools/eu4_parity/rolls_options.py), applied
  from that day through the existing transfer of half the giver's power in every node (eu4_preview_trade.hpp), with a trade
  refresh on the day. This alone moved production within 2% from 527 to 530.
- `bonus_from_merchant_republics` (FUN_14095e190) uses the trade-league factor 1.0 instead of 0.5 when FUN_140b464b0 finds
  the owner in a list held at country +0x1948 (its first entry left out). Inferred: a giver of a diplomatic transfer is in that
  list. With the save's own node powers the 0.5 term is 0.406 for Blambangan (the_moluccas) and 0.374 for Manila
  (philippines), about the goods each was missing. Subjects transferring (Naxos to Venice, Sofala to Zanzibar) already match
  with 0.5, so they are left out. What fills the list is not traced.

| 83 days, seed 3, comparison mode | before | after |
|---|---|---|
| production within 2% | 527 | 537 |
| goods within 1% (goodsplit) | 491 | 502 |
| tax / unrest / treasury within 1 | 580 / 391 / 284 | 580 / 391 / 285 |

Still low with no transfer: KED, RAS, YEM (about -20%) and TSC (-17%); no shared deal, alliance or league was found.

## Production leaders (2026-12-05)

The `production_leader` static modifier (trade_goods_size_modifier +0.1) was not applied. The 1445 save's
`production_leader_tag` list (one tag a good, in the change_price order after a leading unknown entry) names for every good
the country with the highest `produced_goods_value` of it. Mercator now gives that country +0.1 goods produced in the good's
provinces (eu4_preview_economy.hpp). Kano (dyes), Tlaxcala (sugar) and Xiu (cocoa) produced x 1.1 in the save against x 1.0;
Ming leads eight goods. Ties and any minimum amount are not traced.

| 83 days, seed 3, comparison mode | before | after |
|---|---|---|
| production within 2% | 537 | 548 |
| goods within 1% (goodsplit) | 502 | 517 |
| tax within 2% / treasury within 1 | 580 / 285 | 581 / 288 |

## Republic and native regency councils get a ruler at the start (2026-12-05)

163 history files end their pre-start monarchs with a council marked `regent = yes` ("Native Council", "Vijece",
"Landfriedens" ...). In the 1445 save, 143 of them hold a real, non-regency monarch dated 1444.11.11, 144 with personalities:
every native government (117 native_clan_council_reform, 5 native_federation_reform) and every republic (22: free cities,
merchants, signoria, peasants, cantons). The 20 that keep `regency={ }` are monarchies (Bohemia, Hungary, Poland, Portugal,
the Ashikaga shogunate, Firuzkuhids) and tribes (siberian, polynesian, stateless). Inferred rule: a republic or native council
with no heir becomes a ruler at the start. Mercator ended the regency for none of them, so their personalities gave no
modifiers: Salish, Eora, Wichiyena, Ulm and Ragusa (industrious, +0.1 goods) produced x 1.0 against the save's x 1.1. Their
skills and age are drawn as for a new monarch. The code that does it is not traced.

| 83 days, seed 3 | before | after |
|---|---|---|
| comparison mode: tax / production / unrest | 581 / 548 / 391 | 582 / 553 / 400 |
| comparison mode: treasury within 1 / prestige exact | 288 / 451 | 281 / 460 |
| plain run: tax / production / unrest | 529 / 505 / 314 | 539 / 491 / 303 |

The comparison-mode treasury and the plain run's production move with the dice: republics.20 (heated debates, a quarter of a
year's income) depends on the ruler's ADM, and in the plain run 143 more rulers roll random personalities.

## The intolerance static's goods term (2026-12-05)

`intolerance` (static_modifiers: local_unrest -1.25, local_tax_modifier +0.1, trade_goods_size_modifier +0.1, multiplied by a
negative religious tolerance) had only its tax term in Mercator; the goods term had been tried with the tax term's tolerance
and dropped (Kalinga too low). The goods term fits with the tolerance that keeps the legitimacy static's share
(`preview_religion_tolerance(..., true)`, as unrest uses): in the 1445 save Jenne, Kong, Wadai, Nupe and Mewar produce
x 0.800 (0.795) of their raw goods in heathen provinces, -0.1 x 2, where their tax term fits -0.3. Inferred from the save,
not traced.

| 83 days, seed 3 | before | after |
|---|---|---|
| comparison mode: production within 2% | 553 | 596 |
| comparison mode: goods within 1% (goodsplit) | 525 | 580 |
| comparison mode: tax / unrest / treasury within 1 | 582 / 400 / 281 | 582 / 400 / 280 |
| plain run: production within 2% | 491 | 522 |

## Summon the Diet and estate agendas; staggered loyalty drift (2026-12-05)

The 1445 save has 42 countries with `summon_the_diet_counter`. 36 of them summoned the diet on 1444.11.12-15 and seized
land the next day (`recent_estate_agenda`, `recent_land_seizure`). Mercator's AI never summoned it: the interaction's trigger
asks `has_any_active_estate_agenda`, `has_any_estates` and its ai_will_do asks `can_use_crown_land_interaction`, none of which
the trigger evaluator decided. Its ai_will_do is 10, x 10 when every estate's loyalty is in [45.5, 50) and seize_land can be
used; seize_land's is 86.4, so a country summons first only when all its estates sit just under 50.

- **Who is under 50 on day 0.** Start loyalty is 50 and drifts to the equilibrium (30) by (2 + 3 x 0.02 x gap) / 12 a month
  (preview_estate_loyalty_month). 35 of the 36 early diets have save index % 30 of 9 or 10 (Mercator's id is the save index
  + 1; Akkoyunlu, index % 30 = 13, summoned on 11.15). So EU4 runs each country's month on its own day of the month, and those
  countries drifted to 49.73 before the AI's first crown land pass on 11.12. Inferred from the save, not traced. Mercator now
  drifts loyalty on day id % 30 (from 0) of each month, with the start day's slot run on the first simulated day (11.12).
  Ours now summons for 38 countries: 35 of the save's 36, plus Jenne, Kalmar and Merina (the save's Jenne summoned 1445.1.4).
- **The diet** (`estate_crown_land/00_interactions.txt`): estate_privileges_and_agendas_events.3, 9 in 10 AIs get
  `auto_complete_estate_agenda_all`, +5 loyalty and a 20-year +5 influence modifier (`EST_VAL_DIET_SUMMONED`) on every estate.
  `add_estate_influence_modifier` with `estate = all` was ignored; it now gives every estate the modifier. The interaction's
  effect now has the day and a dice (it ran with day 0 and no dice, so a random_list always took its first entry).
- **The event** runs `pick_random_estate_if_present` eight times. This is run natively: one random estate without the flag is
  flagged and `generate_estate_agenda` draws an agenda for it. The AI then chooses an option (one per estate,
  `start_estate_agenda`) by ai_chance. AI events now run `immediate` before the option is chosen, so the options' triggers see
  its flags. Before, every AI chose option 0 (Brahmins, invalid).
- **Agendas** (`common/estate_agendas`, an agenda's estate is its key's `estate_*` prefix): drawn among the estate's agendas
  whose can_select holds, by selection_weight. start_estate_agenda makes it active and runs pre_effect. Each day an active
  agenda whose task_requirements hold completes: its task_completed_effect runs. The draw and the daily check are inferred;
  the native code is not traced. `estate_nobles_improve_prestige` gives +50 administrative power and +10 loyalty. Sosso,
  Kutch, Kochin, Champa, Samoa and Benin completed a nobles agenda in the save and have 50-56 more administrative power than
  Mercator had.
- A province trigger with a variable in place of the number (`base_tax = "province_adm_var"`, estate_church_develop_x) read
  as >= 0 and completed every such agenda. It is now undecided.
- **Comparison mode.** rolls_options.py writes `option TAG estate_privileges_and_agendas_events.3 k`: the estate with a
  completed agenda, or the save's `active_agenda`. It also writes `agenda TAG key auto`. For the 6 agendas still active in the
  save, that is their key and auto 0 (no auto-completion). For completed ones it is `-` and auto 1, because the save does not
  name a completed agenda.

| 83 days, seed 3, comparison mode | before | after |
|---|---|---|
| tax / production / unrest | 586 / 600 / 409 | 584 / 601 / 412 |
| treasury within 1 | 283 | 287 |
| stability buys of the save's buyers made (Kutch, Kochin, Sosso) | 0 of 3 | 3 of 3 |

Plain run (no rolls), same seed: tax / production / unrest / treasury 539 / 522 / 303 / 269 -> 545 / 524 / 299 / 268.

Open: the completed agenda is drawn at random within the save's estate, so the +50 ADM agenda lands on other countries
(Champa, Samoa and Benin still miss it in this seed). Benin and Champa also lose a stability level to an event. Later diets
(1445.1.x: Papal State, Jenne, Kong, Wadai, Nupe, Mewar) follow the drift to below 50 at the next month. Loyalty drift for
day-of-month slots beyond the month's length (ids % 30 = 28, 29 in February) does not run that month (unverified).

## The AI's corruption post (2026-12-05)

The corruption post of the AI budget is `FUN_140121220`. The slider (country +0xed4) is set by `FUN_1400b0fa0` to the post's spending (+0x450, copied from +0x828) divided by the full cost (CORRUPTION_COST 0.05 × autonomy-adjusted development), at most 1.

The post's maximum uses these terms:
- x: the corruption (+0xed0).
- T: max(1, DEBASE_ADDED_CORRUPTION), which is 2.
- u: the share needed (`FUN_1403ed920`, capped at 1).
- base: the yearly corruption without the root-out.
- offset: full cost × base / (u × 1), the spending that holds corruption against its yearly gain.

The post spends nothing when 2x is below the number of loans, or unless u × (−1) + base < 0.001. Otherwise the maximum depends on x:

| Corruption x | Maximum |
|---|---|
| x ≤ T/4 | 0 |
| T/4 < x < T/2 | offset × (x − T/4) / (T/4) |
| T/2 ≤ x ≤ T | offset |
| T < x < max(10, T + 1) | offset + (full − offset) × (x − T) / (max(10, T + 1) − T) |
| beyond that | full |

- The maximum is at most CORRUPTION_BUDGET_FRACTION (0.25) × monthly income.
- The post's minimum is 0.2 × the maximum above T, and 0 otherwise. Its priority is 5x, scaled between T/2 and T.
- The player branch (tag = game +0x1b50) is min 0.2 × full, max full and priority 10x. It does not apply to Mercator's AI.

**Mercator.** `preview_corruption_month` spends the maximum. The minimum and the allocation between posts are not ported, so the maximum is an approximation.

**Save check.** In the save, the 38 countries near 2.0 corruption are the ones that debased. They keep it (EPI 2.011, slider 0.009) and spend only enough to slow its yearly gain, which matches the offset row. Before this change, Mercator rooted their 2 corruption out at up to 0.25 × income.

**Open gap.** The save's other spenders have near-zero corruption (0.002–0.015). Each spent at most about 0.2 of one month's full cost: 12 countries at 0.2 (ENG, POL, SCO, JNN …) and the rest from 0.01 to 0.15. This post does not explain that spending, since it gives 0 at x ≤ 0.5. Ledger slot 27 is now 3.0 against the save's 24.6, where it was 77.0.

Results on the 83-day France1445_02_02 run, seed 3:

| Metric | Comparison mode | Plain run |
|---|---|---|
| Treasury within 1 ducat | 287 → 294 | 268 → 272 |
| Tax within 2% | 584, unchanged | 545, unchanged |
| Production within 2% | 601, unchanged | 524, unchanged |
| Average unrest within 0.05 | 412 → 411 | 299, unchanged |

## Estate influence follows land changes (2026-12-05)

An estate's influence includes 0.5 × its land share. Mercator computes this split at the start (`eu4_preview_import.hpp`) but stored the result once. Land changes in play did not reach the influence. These changes are seize_land's `change_estate_land_share = { estate = all }`, single-estate shares, and privileges with `land_share`. Each of them now moves influence by 0.5 × the change (`preview_estate_land_moved`).

**Why it matters.** The country modifiers of estates scale by influence band (`FUN_140717910`): 0.25 below 20, 0.5 below 40, 0.75 below 60, else 1. The bands are strict. A seizing country's clergy starts at 40 influence with 20% land. Its land falls to 18.57%, so influence falls to 39.29. The clergy's neutral +0.2 tax then scales by 0.5 (+0.1), not 0.75 (+0.15).

**Save check.** In the 1445 save, BLO, SER, SME, TVE, URB, YAR and ZIM showed exactly that 0.05 lower tax modifier than Mercator. They now match.

**Open.** Moscow has the same land (18.571) and the same clergy privileges as Serbia. Its save tax still implies the 0.75 band, and the cause is not found.

Results on the 83-day France1445_02_02 run, seed 3:

| Metric | Comparison mode | Plain run |
|---|---|---|
| Tax within 2% | 584 → 590 | 545 → 550 |
| Production within 2% | 601, unchanged | 524 → 525 |
| Average unrest within 0.05 | 411, unchanged | 299, unchanged |
| Treasury within 1 ducat | 301, unchanged | 272 → 278, with the mothballing change |

**Also found, blocked on recruiting.** 18 non-recruiting countries in the save are about 9.5 ducats under Mercator outside their ledgers: KAF, KTS, OAH, MAT, QOM and others. Each has `military_construction` in a province, a regiment being raised whose cost is not yet in the rolling table.

## History privileges dropped for a missing DLC keep their land (2026-12-05)

A history privilege whose `is_valid` needs an inactive DLC is not held in the 1445 save (6 DLCs). Its `land_share` still moves at the start split. The privilege is granted at the start and later dropped by is_valid, and the drop does not return the land (inferred).

- **Norway.** `estate_nobles_danish_nobility` and `estate_nobles_nobles_instead_of_royal_court` need Lions of the North and give 5% land each.
  - The 1444 save has that DLC and holds both privileges: nobles 50%, crown 25%.
  - The 1445 save has neither privilege, but nobles hold 46.875% (50 × 15/16 after seize_land), with crown at 25%.
  - Mercator now gives the same split. Crown land at 25% (20–30) carries global_tax_modifier −0.1.
- **England.** `estate_nobles_english_villeinage` carries only influence, no land, so the earlier inference from it still holds.

Results (comparison mode, seed 3):
- tax within 2%: 590 → 591;
- estate land matching the save: 581 → 582 of 665.

## Comparison runs replay the save's advisor hires (2026-12-05)

- **What.** `tools/eu4_parity/rolls_advisors.py` now also prints `hire TAG type skill date` for each advisor in a country's seats at the save's date, with its `hire_date`. The 1445 save has 132, all between 1444.11.12 and 1444.12.2. A comparison run hires each one from the country's pool, which already holds the save's advisors (`advisor` lines), at the usual price (`preview_hire_price`, expense 18). It hires on that day, or on the first later day the advisor is in the pool. While any `hire` line is given, `preview_ai_advisors` is off.
- **Why a replay.** The AI's choice depends on its advisor budget post (the funds at country +0x404, filled by an allocation that is not traced; runtime tracing is pending). Rivals, marriages and ruler deaths are replayed the same way. The plain run is unchanged.
- **Effect** (83 days, seed 3, comparison mode):

  | Measure | Before | After |
  |---|---|---|
  | Advisors identical to the save | 598 of 665 | 655 |
  | Treasurers (both / save only / Mercator only) | 8 / 8 / 4 | 16 / 0 / 0 |
  | Tax within 2% | 591 | 596 |
  | Production within 2% | 601 | 605 |
  | Average unrest within 0.05 | 411 | 411 |
  | Treasury within 1 ducat | 301 | 323 |

- **Ledger slot 0 (salaries).** cmpledger shows 436.9 against the save's 293.2. This is the comparison window, not a rule. The save's rolling `lastyearexpense` holds December and January's salaries but not February's, which Mercator's ledger also books; the advisors are hired after the start bookings. Per country, the save's `totalexpensetable` slot 0 equals Mercator's wherever the advisors match (SWE 3.01, DAN 9.03, LIT 6.02, POL 9.03).
- **Left.** 10 countries differ: advisors the save's AI hired and then fired, or replaced within the 83 days (HUN, TUR, VEN, HAB, ARA: higher salaries in the save).

## Comparison runs take the save's event modifiers (2026-12-05)

Random events are per-game dice. 54 country and ruler modifiers that events give (add_country_modifier /
add_ruler_modifier in events/) sit on the 1445 save's countries: Morocco's mor_crisis (10), the African junior cults,
makahiki_mod, Sulu's power_to_nobles (global_tax_modifier -0.1) ... `rolls_options.py <save> <EU4 folder>` prints
`eventmod TAG name date` (the end date); comparison runs give each from the start (the day gained is not in the save;
inferred) until that date. A modifier Mercator's own events also give is not doubled. Modifiers only Mercator's dice gave
are not removed (open).

Seed 3, comparison mode: tax within 2% 599 -> 600; unrest 426 -> 426; production 608 -> 607; treasury within 1 ducat
331 -> 330.

## Comparison runs take the save's negative stability (2026-12-05)

19 countries hold stability -1 (Ardabil... one at -3) in the 1445 save. Six of them lost a ruler in play, which Mercator's
death replay already charges (MONARCH_DEATH_STABILITY_PENALTY 1). The other 13 (Burgundy, Oldenburg, Lan Na, Soo, Ito,
Lauenburg, Cia, Pahang, Yolngu ...) were exactly 2 lower on average unrest in Mercator: negative_stability's global_unrest
-2 per point. Their drops come from random events, which the save does not date. `rolls_options.py` prints
`stabilityloss TAG level`; comparison runs set that level from the start (inferred timing), or after the replayed death.

Seed 3, comparison mode: unrest within 0.05 421 -> 426; production 607 -> 608; tax 599, treasury 331 unchanged.

## Comparison runs take the save's mothballed forts (2026-12-05)

preview_ai_mothball approximates the fort minister (FUN_140157890) and picks the save's set for 114 of 154 countries
with forts. Several of the rest were 1.5 ducats off the save's treasury: Nevers, Thuringia, Trier and Mysore had a fort
mothballed in Mercator that the save keeps (3 bookings x 0.5). `rolls_options.py` prints `mothball TAG province` for the
save's 70 forts at mothball_status 2; comparison runs mothball exactly those, from the same first month-end, and keep the
rule's war check.

Seed 3, comparison mode: treasury within 1 ducat 325 -> 331; ledger slot 8 (forts) 841.2 -> 880.7 (save 897.0).
Tax 599, production 607, unrest 421 unchanged.

## The save's player country in comparison runs (2026-12-05)

The 1445 save is France's game (`players_countries`). France granted no privilege in 83 days (only the history's
estate_nobles_french_strong_duchies) and kept army and fleet upkeep at full (31.3 and 5.8). Mercator ran France as an AI:
four privileges and maintenance cut to 24.2 and 4.3. `rolls_options.py` prints `player TAG`; comparison runs keep the AI's
privilege grants and maintenance cuts off that country.

Seed 3, comparison mode: tax 598 -> 599 (France 9.06 -> 8.70, save 8.70), production 607, unrest 421, treasury within
1 ducat 325 -> 325. France's treasury is 61.1 against 73.3: vassal income 5.2 against 8.9 and trade 12.0 against 14.0 (open).

## "Trading in" a good: the production leader gets the good's modifier (2026-12-05)

Each trade good's `modifier = { }` block (common/tradegoods) is the "Trading in X" modifier source (TRADING_IN, built in
FUN_140d34d40 for each good). Mercator now gives it to the good's production leader, the same country that gets the
production_leader static (trade_goods_size_modifier +0.1), and moves it when the leader changes.

Evidence (inferred, the holder rule is not traced): the 1445 save's `production_leader_tag` names Ming for tea, and Ming
pays exactly 0.9 x Mercator's advisor prices and salaries (158.4 against 176.0), tea's advisor_cost -0.1, with no other
source. France leads wine (global_unrest -1) and its average unrest was 1.31 above the save's; it is now 0.31 above.
Whether the holder also needs a minimum share is not traced (France holds 12% of the world's wine).

Seed 3, comparison mode: tax 598 -> 598, production 607 -> 607, unrest 421 -> 421, treasury within 1 ducat 324 -> 325.
Ledger slot 18 (hiring) 2,230.9 -> 2,213.3 (save 2,223.8).

**Not before the start armies (2026-12-05).** With the bonuses in place when the start armies were raised, grain's
land_forcelimit_modifier (+0.2) gave Ming 113 regiments against the 1445 save's 94 (0.75 x its 126 limit without it). The
bonuses now apply only once the start armies are raised (inferred). Ming 94 regiments; army upkeep 82.3 against the save's
87.9 (was 99.7).

Open: Ming still takes a 562-ducat bank loan in its first week; its end treasury without the loan is 58 below the save's.

**Open: start prestige +2.** About 30 countries hold 2 more prestige than Mercator in both saves (1444 two days in, and
1445): Sweden -3 for the subjects' -5, Cyprus, Epirus, Ragusa, Palatinate, Granada and Trebizond 7 for +5. Neither
their histories nor their relations explain it. RIVAL_PRESTIGE_BONUS (0.25) is battle prestige against a rival (combat,
FUN_140220450), not this. It moves the royal marriages' legitimacy cost (-2 for the partner with more prestige) to the
other side: about 40 countries are 0.12 off on average unrest (3 legitimacy points through the legitimacy static).

## Religions' own advisor_cost, and the save's debasers in comparison runs (2026-12-05)

- **Advisor cost from the religion.** common/religions' `country = { }` block is not in a country's start modifiers
  (preview_religion_modifier). Theravada (`buddhism`) has advisor_cost -0.1, and the 1445 save's Ayutthaya, Khmer, Lan
  Xang and Ava pay exactly 0.9 x Mercator's hire prices. Salaries and hire prices now add the religion's advisor_cost
  and category cost.
- **Debasers.** `rolls_options.py` prints `debase TAG` for every country whose save holds `debase_recharge_need`. In
  comparison runs only those countries debase; the rule's other checks are unchanged. The non-embezzler test (A - B) is
  still not identified.

Seed 3, comparison mode: tax 598 -> 598, production 607 -> 607, unrest 419 -> 421, treasury within 1 ducat 323 -> 324.
Ledger slot 18 (hiring) 2,251.1 -> 2,230.9 (save 2,223.8); slot 9 (loans) 1,058.8 -> 956.8 (save 336.0).

## Comparison runs replay the save's AI autonomy cuts (2026-12-05)

The 1445 save holds `autonomy_decreased` on 14 provinces (ENG, ARA x2, GEO, VIJ, BEI, NOV x3, XIU x2, ETH, MIR, MOS),
with end dates 1474.11.13 to 1474.12.14. The modifier lasts AUTONOMY_CHANGE_DURATION (10950 days) x
(1 + autonomy_change_time), so the AI issued the lower-autonomy command (FUN_140aaa250) between 1444.11.13 and
1444.12.14. Mercator's AI never lowers autonomy, so those provinces sat 25 autonomy higher, with 10 less unrest.

- `rolls_options.py` prints `autonomy TAG province date` (EU4 province id, the modifier's end date).
- Comparison runs apply `preview_change_autonomy(..., lower)` on end date - 10950 days, retrying until the command's
  checks pass. autonomy_change_time is taken as 0 (inferred). The province id is matched through `original_id`.
- The AI's own decision to lower autonomy is not traced (open).

Seed 3, comparison mode: tax within 2% 596 -> 598, production 605 -> 607, unrest within 0.05 418 -> 419, treasury
within 1 ducat 323 -> 323.

## Fetishist cults and dreamtime stories (2026-12-05)

- **Rule (from the files).** `common/fetishist_cults` holds the cults (shamanism) and the dreamtime stories. The one a country holds applies its modifiers as a country modifier: `waaq_cult` global_unrest −2, `central_african_ancestor_cult` tolerance_own +2, `ancestor_story` global_unrest −2, `mwari_cult` discipline +0.025, and so on. Mercator had no cults, so every shamanist and dreamtime country was missing them.
- **Which one.** The 1445 save names it per country (`fetishist_cult`). There are 56: mwari 13, cwezi 11, roog 9, crow_story 8, Central African ancestor 5, ancestor_story 5, enkai 2, waaq 2, yemoja 1. The AI picks by the cults' `ai_will_do`; the pick is not traced, and several cults tie at factor 10. Comparison runs therefore read it from the rolls file (`cult TAG key`, from `tools/eu4_parity/rolls_options.py`) and apply its modifiers from the start. The plain run picks none (open).
- **Effect** (83 days, seed 3, comparison mode): average unrest within 0.05 411 → 418 (Zimbabwe, Nkore, Sukuma, Mfaya, Larrakia, Kaurna, Noongar, Lunda, Ndongo …). Tax 596, production 605 and treasury 323 are unchanged.
- **Left.** Yolngu is now 2 below the save, which holds stability −1 against Mercator's 0. Some mwari and roog countries are still 1–1.5 more restless, for reasons not yet found.

## Open: the Indian sultanates' heathen unrest (2026-12-05)

- **Observed** (83 days, seed 3, comparison mode). Every Indian Muslim sultanate whose provinces are all Hindu is more restless in Mercator than its saved `average_unrest`: Bengal +1.18, Bahmanis +1.26, Delhi +2.41, Gujarat +1.74, Jaunpur +1.41, Khandesh +1.67, Kalpi +1.37, Kashmir +1.49, Nagpur +1.5, Malwa +0.84, Sirhind +0.85. The African Muslim states whose provinces are all heathen (Jenne, Nupe, Wadai) match the save. The Ottomans (49% heathen) are +0.54.
- **Mercator's heathen tolerance for these.** Base −3, `indian_sultanate_reform` +3 and legitimacy +1 (at 100) give 1, so the province unrest is −1. Gujarat's ruler is `tolerant_personality` and gets 1.92. The saves fit about one more point of tolerance, or −1 unrest, on the Hindu provinces. This matches the intolerance tax term's open "Bengal, Jaunpur and Gujarat −1 rather than 0" (`preview_religion_tolerance`).
- **Ruled out:** the religious schools (hanafi `adm_tech_cost_modifier`, jafari `shock_damage`, ismaili legitimacy …), piety's statics, the iqta mechanic (interactions only), the Sunni and Shia `country` blocks, extra estates (the save has only church, nobles and burghers), and province modifiers (none common to these provinces).
- **Not ported**, because the source is not found; a trace of the tolerance getter in eu4.exe is the next step.
- **The tolerance getter (traced, FUN_140300720).** Arguments: the country, the province and the kind (0 own, 1 heretic, 2 heathen).
  - Own: the country's `tolerance_own` (0x7c), with no cap here.
  - Heretic: `tolerance_heretic` (0x7d) + the province's `local_tolerance_of_heretics` (0x266), at most `tolerance_of_heretics_capacity` (0x1b8).
  - Heathen: `tolerance_heathen` (0x7e) + `local_tolerance_of_heathens` (0x267), at most `tolerance_of_heathens_capacity` (0x1b9; base_values 3).
  - Each modifier read goes through a hook object, `DAT_142358080` + 0x2ec0 / 0x2f20 / 0x2f80 / 0xe680 / 0xe6e0 / 0xa540 / 0xa5a0, whose vtable +8 may change the value. It is not identified, and is the next place to look for the Indian sultanates' missing point.
  - Mercator does not apply the capacity cap yet. No country at the start is above 3, so the 83-day metrics are unaffected.

## Fleet upkeep in fixed point, with the technology's naval_maintenance (2026-12-05)

`FUN_1403c6010` works in thousandths and truncates at each step. The yearly factor is divided by 12 first, as an integer: `(factor × 1000) / 12000`, so heavy ships pay 8, light ships 2, galleys and transports 3 thousandths of their cost a month (not 8.33, 2.5, 3.33). Then, each truncated:
- × the unit cost in thousandths (`FUN_140348330`);
- × (1000 + the value at country +0x2440 +0x5c) / 1000. This is the technology's `naval_maintenance`: diplomatic technology 3 (the Early Carrack) gives +0.1, technology 6 another +0.1 (common/technologies/dip.txt);
- × (1000 + 20 × the technology level) / 1000;
- × max(100, 1000 + `naval_maintenance_modifier`) / 1000.

The ships are summed, and the total is × (0.5 + slider / 2) (`FUN_14034b180`). The slider applies to the total: Gotland at slider 0 is 0.213 = 0.426 / 2, while halving each ship would give 0.211.

Checked against each save's `lastmonthexpensetable` slot 7, by navy composition:
- 1444 save: 253 of 280 navies exact (before, with the float formula: 0 exact, 5–13% high). The 27 left mix in country ship-cost or maintenance modifiers;
- 1445 save: natives' war canoes 0.018 a canoe at slider 0 (36 thousandths × 1.02 = 36.7, truncated to 36, then halved).

Mercator's 83-day fleet total was 405.7 against the save's 380.0 (+6.8%). Mercator uses the military technology level for the 0.02 step; every country starts with equal levels, so the tree is not yet settled.

## Start prestige: +2 for each accepted culture the history adds (2026-12-05, inferred)

This was the open "start prestige +2" group. Two days into the 1444 save, countries whose history adds accepted cultures start at the ±5 plus 2 for each one:
- one culture: 52 of 53 at +2;
- two cultures: 11 of 13 at +4.

It holds even for Toulouse, whose `add_accepted_culture` names its own primary culture, and for tags not on the map (Finland, Scandinavia, the Netherlands). Alliances, rivals, heirs and rank do not explain it. The effect's engine code is not traced: `add_accepted_culture` is found only in the effect-name table (`FUN_14094e1d0`). This is an observed rule, not a decompiled one.

Mercator adds `2 × history_accepted_cultures` after the start armies (`world_preview_win.cpp`). The extra prestige decides who is the higher party in the save's royal marriages, and so who loses FORM_MARRIAGE_HIGHER_PRESTIGE legitimacy, which moves unrest through the legitimacy static.

83-day run, seed 3: unrest within 0.05 went from 426 to 438. Tax (605), production (607) and treasury (337) are unchanged.

## Uncontested cores cost prestige (2026-12-05)

`FUN_140934640` applies the static `uncontested_cores` (prestige −0.1 a year), scaled by an integer count at country +0x20f4 (scale = count × 1000; the static sits at the statics table +0x7f0, `FUN_1408ed850`). The count is the cores the country holds on provinces another country owns.

In the 1445 save, a country's prestige was 0.041 below Mercator's for each such core: 1 core, −0.040 to −0.043 (31 of 44 countries); 2 cores, −0.083; 4 cores, −0.164. That is Mercator's 5 prestige updates × −0.1 / 12.

Which cores count is inferred:
- leaving out cores on the country's own subjects' provinces fits 56 of the 84 countries with such cores (counting all of them fits 49);
- the rest pay less or nothing, unexplained (for example Naples on Aragon's provinces, Afghanistan on the Timurids', Hungary on Croatia's).

These small prestige amounts decide who is the higher party in the save's royal marriages, and so who loses legitimacy.

83-day run, seed 3: unrest within 0.05 went from 438 to 442 (443 when counting all cores). Tax 605, production 607 and treasury 337 are unchanged.

## Unrest sees legitimacy's tolerance as of the year end (2026-12-05, inferred)

The legitimacy static gives tolerance +2 × (legitimacy − 50) / 100 as well as global_unrest. In the 1445 save, the province religion term takes that tolerance share as it stood at the year end, not from the current legitimacy.

Of the countries that lost 2 to 5 legitimacy to royal marriages:
- those married from 1444.12.31 on (about 30, for example Mann, Jaffna, Ogasawara, Hejaz) are less restless than their current legitimacy gives, by exactly 0.02 per point lost (+0.04, +0.06, +0.10 in Mercator);
- those married between 1444.11.13 and 12.30 match;
- countries with one marriage in each period are off by half.

The global_unrest share follows the current legitimacy. The engine code for the cache is not traced.

**Mercator:** `preview_refresh_tolerance_legitimacy` stores the legitimacy scale at the start of 31 December, before that day's replayed marriages. `preview_religion_tolerance(..., with_legitimacy)` uses that stored scale. Before the first refresh it uses the current one.

83-day run, seed 3: unrest within 0.05 went from 442 to 462. Tax 605, production 607 and treasury 337 are unchanged.

## AI recruiting replayed in comparison runs (2026-12-06)

**What is ported.** The purchase (`preview_recruit`): manpower 1,000 a regiment, the unit's build time, and the price, now the unit cost `FUN_140348330` (`preview_unit_cost`: base × (1 + the type's and the global cost modifiers), at least 20%) in place of a flat 10 ducats. The 1445 save's constructions cost 10, 9.5, 9 and 8 for infantry, as the cost modifiers give.

**What is replayed.** Who recruits, and when. In EU4 it is decided by the AI's budget funds (country +0x404 – +0x410, see EU4_AI_TRACE.md "Recruiting"), whose writer is not found statically. So comparison runs replay the save's recruiting, as they already replay advisor hires and debasing. `tools/eu4_parity/rolls_options.py` writes `recruit TAG province date unittype` lines:
- Units still being built: each province's `military_construction` (its `start_date` and `type`).
- Units already finished: the cost in `lastyearexpense` slot 11 (raise army) or 12 (build fleet) that no construction accounts for.
  - That table holds no one-off spending begun after 31 December. In the 1445 save every construction begun in January is missing from it and every earlier one is in it (0 contradictions over 189 recruiting countries, against 8–23 for any later cutoff).
  - Each finished unit is begun on 1 December, in the capital, of the country's own construction type, else its basic infantry or galley (inferred: the earliest construction still running began on 8 December, and a regiment takes about 57 days).
- 265 lines, 216 countries (the save's 189 with slot 11 spending, plus those whose only units were begun in January or are ships).

`preview_replay_recruits` buys each one on its day, through `preview_recruit`, retrying daily until it can be paid. Plain runs still recruit only at war.

**Measured** (83 days, seed 3, meta1445):

| | Before | After |
|---|---|---|
| Save's recruiting countries that recruit | 0 of 189 | 189 of 189 |
| Treasury within 1 ducat | 337 | 499 |
| Treasury within 5 ducats | 420 | 610 |
| Ledger slot 11 / 12 | 0 / 0 | 2,702.5 / 140.0 (the save, with its 1445 constructions: 2,679.0 / 140.0) |
| Tax / production / unrest | 605 / 607 / 462 | unchanged |


## Rivals in the opinion (2026-12-06, inferred)

The opinion range (`preview_opinion_range`) now counts the fixed opinion modifiers `rival` (−100), for each of the holder's rivals from the day it chose them, and `allied_to_rival` (−25), once, when the other is allied with one of them. Their place in `FUN_1403d32b0` is not traced; the values are the game's `common/opinion_modifiers`.

**Evidence.** `statue_in_restraint_of_appeals` (decisions/Civic.txt) needs the Pope's opinion of the country below −50, and its `ai_will_do` is 0 for Latin, French and Iberian cultures unless that opinion is below −100. The 1445 save's holders are Provence, Savoy, Siena and Venice; the Pope rivals Provence, Venice and Savoy (the rolls file's `rival` lines). Mercator's Savoy took it before only because the opinion was undecided.

**Measured** (83 days, seed 3, meta1445):

| | Before | After |
|---|---|---|
| Statue holders matching the save | 1 of 4 (SAV) | 3 of 4 (PRO, SAV, VEN; Siena open) |
| Venice's dissolution_of_the_monasteries (in the save) | no | yes |
| Tax within 2% | 605 | 612 |
| Average unrest within 0.05 | 462 | 471 |
| Production within 2% | 607 | 604 |
| Treasury within 1 ducat | 499 | 495 |

The production and treasury losses are random events rolled differently once the decisions change the dice (Oglasa and Jamalpur gain or pay event money the save does not show), not this rule.


## Value-scaled statics follow their values daily (2026-12-07)

The statics scaled by a country value (legitimacy, horde unity, devotion, meritocracy, army and navy tradition, piety, religious unity, maintained forts, power projection) were applied once a month, before that month's changes to the values. The 1445 save's unrest shows the current legitimacy instead. Sweden is at legitimacy 95.0 and average unrest -6.8 (legitimacy's global_unrest -4 x (95 - 50) / 100 = -1.8). Mercator had 95.0 and -6.88, from the month before's 97. Mercator now applies them daily (inferred: the engine recomputes a country's modifiers when its values change; the call is not traced).

83-day run, seed 3: tax within 2% 612 -> 615, unrest within 0.05 471 -> 474; production 604, treasury 398 unchanged.

## EU4's rolling ledger, as the save holds it (2026-12-07)

The comparison runs' economy dump now also writes `yearledger`: the ledger as EU4's rolling table (lastyearincome / lastyearexpense) would hold it. That table holds the start bookings twice, the December and January ticks, and nothing booked after the 1 January tick (see the open-gaps table: no construction begun in January, not the 1 February salaries). So `yearledger` is the ledger at the end of the month tick before last, plus the start bookings once more (inferred: a month's table closes into the year table one tick late). Scripts: `LEDGER=yearledger python tools/eu4_parity/cmpledger.py` / `recpf.py`.

What it shows (run Y1): the save's 189 recruiters all began in 1444, while Mercator's AI had begun only 52 by then (25 of them the save's). Mercator recruits about a month late (see "The funds are not a drip" in EU4_AI_TRACE.md). It is a diagnostic. The start's trade is booked at 2x in each start booking there (4x in all), against the 2x in all the cumulative ledger matches. So the year table's trade (2,294 against 1,831) and army upkeep are not for comparison, and the goal's ledger scores stay on the cumulative ledger.

## Liberty desire and subject payments: traced in part (2026-12-07)

**Who pays.** Of the 1445 save's 97 paying subjects, 81 pay exactly Mercator's amount (ratio 0.97 - 1.03). The gap (save 73.8, Mercator 88.1) is:
- Liberty desire. The six subjects at 50% or more (`cached_liberty_desire`: Geneva 87, Sirhind 77, Syria 65, Transoxiana 62, Gondwana 57, Khalkha 55) pay nothing, or only before rising past 50 (Geneva 1.24 against 1.62). Five paid one or two months only (Bundelkhand 46.7, Farsistan 44.4, Afghanistan 35.5, Kalpi 35.4, Janjira 32.9: Mercator pays 2 - 4x), as they fell below 50. Mercator pays 14.9 to the six and 4.1 too much to the five.
- France's five appanages pay 1.7x Mercator's (0.59). The save's January month pays 0.15 of their tax, as Mercator does. The two start bookings must therefore have paid about 0.35 of it: a vassal_income source France has at the start and loses at once (likely the reform France drops; inferred). Not changed: it moves Mercator away from the save until liberty desire is in.

**The calculation (`FUN_1403ca1a0`, the liberty desire breakdown; the tooltip and the value come from the same code).** A sum of terms, each held within MIN_ / MAX_LIBERTY_DESIRE_INFLUENCE (-100, 100000 in thousandths):
- the overlord's war exhaustion x LIBERTY_DESIRE_WAR_EXHAUSTION (1) and mercantilism x _MERCANTILISM (0.25), when the subject type counts them (+0x11d);
- relative power, for each of land, sea and economy (`FUN_1403b22d0`, the subject type's relative_power_class): x LIBERTY_DESIRE_RELATIVE_POWER (75). Economy is the development (+0xe28) of the subject (with those of its class) over the overlord's + 1. Land and sea compare the cached land strength (+0x96c0, `FUN_14093c790`: each army's strength, scaled down for armies raised recently against a define), naval strength (+0x9968, `FUN_14036e7a0`: ships x their tech-dependent combat values / 0x50000) and +0x96c8 (`FUN_14093ca70`, manpower x a modifier), each over the overlord's, as /4000 shares;
- historical friend -50 / rival +50, opinion (x -0.1 positive, x 0.2 negative), annexation, trust x -0.4, the overlord's diplomatic reputation x -3, diplomatic technology x 5 per level above the overlord, negative prestige, same dynasty, horde +10, royal marriage -5;
- the subject type's base_liberty_desire (+0x188; appanage 35), tariffs, administrative efficiency (colonies), the subject's liberty_desire modifier (0xc9) less the overlord's reduced_liberty_desire modifiers (0xca, and 0x11a / 0x263 for same or other culture group);
- the overlord's actions (embargo of rivals, support loyalists, send officers, divert trade), agitate for liberty (+0x22ac), temporary liberty desire (+0x22a8), estate loyalty terms and revolution spread.

**Not ported.** The land and naval strength measures need the armies' and fleets' combat values (units, technology, leaders, recent recruitment). Development alone does not order the save's subjects (Geneva 13 against Savoy's 75 is at 87; Sirhind 105 against Delhi's 58 at 77; Syria 97 against the Mamluks' 242 at 65). Closed for now after the time cap: vassal payments stay an open gap (88.1 against 73.8).

## The remaining unrest misses are rolled events, not rules (2026-12-07)

Of the 83-day run's unrest misses, 18 are ±0.08 / ±0.12: legitimacy differences of 2 or 3 points (global_unrest −4 × (legitimacy − 50) / 100). The 1444 and 1445 saves show these are event outcomes, not rule gaps: legitimacy jumps by exactly −2, −3 or −5 in the save, and Mercator rolls the same jumps on other countries. Example, the same −5 event pool: the save hits TKI, UTN, PEG and MYA (100 → 95), Mercator TKD, KKC, HSE and MCM (100 → 95); BYZ −2 and SWE −5 in the save, SUL −3 and CAS −5 in Mercator. Matching them needs EU4's event rolls, which the comparison inputs (rolls_norec) do not hold for these events. Not changed.

## AI ship building: traced in part, not ported (2026-12-07)

**The purchase (`FUN_140169d70`, the recruiting minister's naval helper, every second update).**
- **Wanted ships.** `FUN_140180550(country +0x3d8, heavy, light, galley, transport)` turns the current counts into wanted counts: the naval force limit split by type (transports from the land force limit / 2, at most NAVAL_... × FL; galleys and light ships from defines at 0x14233e344 / 0x14233e54c), raised to the AI's stored targets (+0x324 – +0x330), and kept when the total does not fall.
- **The gate.** With wanted > current, ports (+0x1c74 > 0) and at least one ship: the navy post (+0x444) must exceed twice the fleet's current upkeep plus one ship's upkeep (`FUN_1403c6010`, `FUN_14034b660`, `FUN_14034b180`). The type comes from `FUN_140169300`; the upkeep with that ship added must stay below the post.
- **Money.** The ship's cost (`FUN_140348330`) must be within the navy fund (+0x40c); otherwise the country only flags that it wants money. The port is the best-scored coastal province (its own or a subject's with liberty desire under the define at 0x14233d9e8), and the build is a budget request (`FUN_14011eda0`, desire 10000).
- **Upgrades.** At peace, a ship whose type level × the define at 0x141dc1708 is below the best available type's first goes to `FUN_140169b10` (refit).

**What the sampled EU4 run shows.** The navy fund (+0x40c) is mostly emptied back to the pool: at the end its quartiles are 0 / 0 / 0.41. Clear ship purchases from it: SWE (10 and 11), MSY (20), PAP (13), GUJ (6). The save's builders are SWE, SYR, MSY, TUN and FRS, so only two of the save's five build in the run too: who builds changes from game to game.

**The navy post (+0x444) against Mercator's.** Mercator's navy post is the fleet's upkeep at the peacetime slider. EU4's, on 1445.1.5, is exactly twice it (the upkeep at slider 1) for 73 of 278 countries with fleets (ENG 3.95 / 1.87, CAS, POR), and below it for most small countries (deficit cuts: 0.03 against 0.22 for the Irish minors). Deciles of EU4 / Mercator: 0.40, 0.54, 0.68, 0.86, 1.13, 1.73, 2.0, 2.0, 2.21. So the post needs the budget allocator (below), which is not ported.

**Why not ported.** The gate needs the navy post at least twice the current upkeep. Mercator's post equals the upkeep, so it builds nothing. Porting needs the allocator's navy post, and the target (50 ducats over 3 to 5 countries) changes between EU4 runs of the same save.

## The budget allocator, tried (2026-12-07)

`MERCATOR_BUDGET_ALLOC=1` runs a port of the monthly allocation as read so far: posts for advisors ([0.15, 0.35] × income), army, forts, state, navy and savings with their minimums and maximums; surplus handed out by priority in steps of half the first post's maximum (savings takes the rest); deficit cut from the lowest priority up. 83-day run, seed 3, against the committed default:

| | recruiters (save's 189) | treasury within 1 | army post within 0.05 of EU4's |
|---|---|---|---|
| default (Y8) | 265 (156) | 397 | 408 |
| allocator (A1) | 54 (26) | 351 | 285 |

The allocator's army post is too small (quartiles of Mercator − EU4 as a share of income: −0.17, −0.03, 0.00), so it stays off. The priorities or the step size are wrong; reading `FUN_140123ae0` / `FUN_140123f70` again is the next step.

**Followed up (2026-12-07), still open.** The saves hold `root_out_corruption_slider`. In the 1444 save every existing country is at 0 (absent). In the 1445 save, 92 of the 116 spenders are back at 0 and 18 sit at 0.05 (5 at 0.01, 1 at 0.03): the AI raised the slider while corruption ticked above 0 and lowered it again. Their spending, as a share of one month's full cost, follows the end corruption (0.003 → about 0.03, 0.006 → 0.06, 0.012 → 0.10), which is the share needed (`FUN_1403ed920`) paid for a month or so. `FUN_140121220` gives an AI country minimum and maximum 0 at x ≤ T/4 (only the tag at game +0x1b50 gets 0.2 × full), so this spending does not come from the post's limits. It comes from the spending carried in +0x828 (copied to +0x450 before the record is built), which is written by the allocation step, the same unfound writer as the funds (see "The funds are envelopes of the treasury" in EU4_AI_TRACE.md). Time cap reached; slot 27 stays at 2.6 against 24.6.

**The 2-day 1444 check (2026-12-07).** `tools/eu4_parity/run1444.sh` against England1444_11_13, seed 3: at 871bd25 and at HEAD alike, tax within 2% 379 of 665, production within 2% 368 of 657, treasury within 1 383 of 665. Phase 2 changes nothing in the first two days.

**Phase 2 notes (2026-12-07).**
- **Treasury 397 against the 398 baseline.** The one country lost is Navarra: under the traced war list it militarises (no allies), as EU4's own army post shows (0.75 x income in the sampled run), and in Mercator it then raises a regiment from the 10 ducats its land fund holds by day 55. EU4's land fund for Navarra stays at 0 all window (one 4.84 transfer out on 1444.12.4), so it never recruits. The gap is the funds' writer, not the war list.
- **Vassal payments, the subjects that differ.** Six subjects at 50+ liberty desire pay nothing in the save (SRH, SYR, TRS, GDW, KHA, and GNV only before it rose), 14.8 ducats that Mercator pays. Five more under the Timurids, Malwa and Delhi (FRS, AFG, KLP, JAN, BND, liberty desire 33 - 47 at the end) pay about half Mercator's: one month of two, so they were at 50+ for a month. France's appanages pay 1.7x Mercator's (the start booking, see above). Porting needs the liberty desire value, whose relative-power terms need the land and naval strength (+0x96c0, +0x9968).

## Liberty desire's relative power, traced further (2026-12-07)

**`FUN_1403b22d0(overlord, out, …, class c, subject …)`.** Called by `FUN_1403ca1a0` three times (c = 0 land, 1 sea, 2 economy) and the three results are summed, each × LIBERTY_DESIRE_RELATIVE_POWER (75) / 1000 and clamped.
- The denominators are the overlord's own land strength (+0x96c0), naval strength (+0x9968), manpower strength (+0x96c8) and development + 1 (+0xe28), plus its own overlord's when it has one (`FUN_1403b20c0`).
- The numerators sum the subjects in the overlord's subject list (+0x1a18) grouped by the subject type's `relative_power_class` (subject_types: 0 none, 1 only itself, otherwise all subjects of that class; vassal and march 2, appanage, daimyo and personal union 1), and the countries supporting their independence.
- **Land** (c = 0): (2 × manpower ratio + land strength ratio, the latter at most 2000) / 4, in thousandths. When the overlord passes `FUN_1409fabe0` (navies count), the land strength ratio is halved and **sea** (c = 1) is the naval ratio / 2 / 4. **Economy** (c = 2): development ratio / 4.
- **Manpower strength** (+0x96c8, `FUN_14093ca70`): the current manpower (+0xdbc) × (a military technology value at +0x2440 +0x58 + modifier 0x1e0) / 1000, plus a force-limit term (`FUN_140347b60`) and, with the flag, the same for the subjects.
- **Land strength** (+0x96c0, `FUN_14093c790`): the sum over armies of `FUN_140d46800`, itself the sum of each regiment's `FUN_140ae0f00` (its combat value: unit pips, technology, discipline, strength), scaled down for armies raised within a define's months.

**Checked offline against the save** (`ld.json` from the 1445 save: subject type, development, manpower and regiments of both sides): with max manpower in place of the manpower strength, the land term alone exceeds 75 for small vassals (Gondwana and its two fellow vassals of Malwa sum to 2.7x Malwa's manpower), against the save's 57. So the manpower strength's other factors and the regiments' combat values are needed; a port from counts would be calibration, not the rule.

**Status.** Not ported. Liberty desire's remaining inputs are `FUN_140ae0f00` (each regiment's combat value) and the manpower strength's force-limit term, plus the smaller terms (opinion, trust, diplomatic reputation, dynasty) Mercator does not keep for AI pairs.

**Regiment value (`FUN_140ae0f00`, 2026-12-07).** Each regiment counts as its men (+0x28) × a quadratic in the country's +0x9878 (defines 0x14233eb4c – eb58) × its type's combat value (`FUN_140ae01d0`, cached per type) × a quadratic in its morale share (defines 0x14233eb2c – eb38, when `FUN_140adcb50`) × `FUN_140ae1330` (cached per country). Naval strength (`FUN_14036e7a0`) is each ship's hull share × (`FUN_140aebeb0` + `FUN_140aecb80`) / 0x50000; the save keeps it as `navy_strength`.

**Offline test with counts in place of values** (regiments and current manpower for the strengths, the save's development; 89 subjects): the estimate is far off (save − estimate quartiles −68, −34, −30), and only 19 of 89 fall on the right side of 50. The subjects of one overlord share the class-2 sums but differ a lot (Timurid vassals: Transoxiana 62, Farsistan 44, Afghanistan 36, Sistan 33, Khorasan 29). With 0.25 × the subject's own development taken out, the Timurid five sit at 24 – 30, but Malwa's three at 31 – 52 and Delhi's two at 31 and 51. So the per-pair terms (opinion, trust, the overlord's diplomatic reputation) are as large as relative power, and Mercator keeps none of them for AI pairs. Porting liberty desire to within 10% of the save's vassal payments needs AI opinions and trust as well as the strength chain.

## Liberty desire's effect on payments, with EU4's values replayed (2026-12-07)

**Rule.** A subject at 50 or more liberty desire pays its overlord nothing. This is EU4's rule as the game describes it, and the saves agree: 82 of the 88 subjects are on the same side of 50 in the 1444 and 1445 saves. The six above 50 in both (Sirhind 87 → 77, Syria 76 → 65, Transoxiana 74 → 62, Gondwana 54 → 57, Khalkha 52 → 55; Geneva 17 → 87 rises) pay nothing in the 1445 save, except Geneva before it rose. The four that fall below 50 between the saves (Bundelkhand 62 → 47, Farsistan 55 → 44, Afghanistan 54 → 36, Janjira 61 → 33) pay only the later months. The branch in eu4.exe is not traced.

**The value.** Not computed (`FUN_1403ca1a0`, above, needs the strength chain and AI opinion and trust). Comparison runs read `cached_liberty_desire` from both reference saves (`liberty TAG date value`, written by `tools/eu4_parity/liberty_lines.py` into the norec rolls file), linear between the two dates (inferred). Other runs have no values, and every subject pays as before.

**83-day run, seed 3 (L1, against Y8):**

| | Y8 | L1 |
|---|---|---|
| vassal income / expense (save 73.7 / 73.8) | 87.6 / 87.6 | 68.0 / 68.0 |
| tax / production / unrest | 615 / 604 / 474 | 615 / 604 / 474 |
| treasury within 1 | 397 | 395 |
| recruiters (save's) | 265 (156) | 265 (156) |

The two treasury matches lost were coincidences: Transoxiana matched only because Mercator charged it the 8.3 vassal fee it does not pay; it recruits 10 ducats' worth in the save, which Mercator misses. Malwa matched with its trade 0.8 short and its vassal income 0.3 high.

## Liberty desire computed (2026-12-07)

**Port.** `preview_update_liberty_desire` (eu4_preview_military_sim.hpp) computes each subject's liberty desire monthly, before payments, for vassals, marches, appanages, daimyos and personal unions (other subject types: not computed, they pay as before). The terms of `FUN_1403ca1a0` that Mercator has inputs for:
- the subject type's base_liberty_desire + liberty_desire_development_ratio x the subject's development (common/subject_types, copy_from applied);
- relative power x 75: land = (2 x manpower share + regiment share) / 4, economy = development share / 4, each share = subjects / (subjects + overlord). Class 1 counts the subject alone, class 2 all the overlord's class-2 subjects. **Inferred:** max manpower and regiment counts stand in for the strength values (`FUN_14093ca70`, `FUN_140ae0f00`), and the share form a / (a + b) (fits the saves better than a / b);
- trust (trust - 50) x -0.4 with trust **85 for every subject (calibrated)**: 59 of the 63 vassals in the 1444 save start at 85 (the others 70 - 95 after start-date wars); appanages and daimyos store no trust_value, and 85 fits them (their residuals were a constant +14 at 50);
- opinion of the overlord (x -0.1 when positive, x -0.2 when negative): +50 for the subject relation (**fitted** for every type), same religion +25 or -10, the overlord's core on the subject's land -20, same dynasty +15, royal marriage +25. Event and war opinion modifiers are not tracked;
- diplomatic tech above the overlord's x 5, same dynasty x liberty_desire_same_dynasty, royal marriage -5, negative prestige x liberty_desire_negative_prestige.

Not counted: the overlord's diplomatic reputation, historical friends and rivals, the liberty_desire / reduced_liberty_desire modifiers, war exhaustion, mercantilism, independence supporters.

**Offline fit** (the same formula on the saves' own inputs): the 1444 save 66 of 101 within 5 and 92 on the same side of 50 (with trust 50 for appanages and daimyos: 33 and 88). The remaining misses are systematic: the Timurid, Mamluk, Malwa, Delhi and Oirat vassals 5 - 30 too low, Orléans 18 too high.

**Mercator, 83-day run (seed 3)** against the 1445 save: 88 subjects, Mercator - save quartiles -10.2 / -7.2 / -2.7, 27 within 5, 84 on the same side of 50. Wrong side: Geneva (15 vs 87, an event), Gondwana 31 vs 57, Syria 39 vs 65, Khalkha 39 vs 55.

| Run | tax | prod | unrest | recruiters (both) | treasury within 1 | vassal 5 / 21 (save 73.7 / 73.8) |
|---|---|---|---|---|---|---|
| L1, the saves' values replayed | 615 | 604 | 474 | 265 (156) | 395 | 68.0 / 68.0 |
| LC, computed | 615 | 604 | 474 | 264 (156) | 397 | 79.7 / 79.7 (+8.1%) |

2-day 1444 check unchanged (379 / 368 / 383). Scoring: `tools/eu4_parity/cmpliberty.py` (the economy dump's `vals ... liberty=`; the dump also gains `stability=`).

**Unrest and stability (2026-12-07).** With `stability=` in the economy dump, Mercator's stability on day 83 equals the 1445 save's for 654 of 665 countries (7 at -1 against 0, 4 others off by 1). Stability is therefore not the source of the unrest gap (474 of 665 within 0.05, target 520); the remaining causes are those in the unrest sections above.

**Phase 2 close-out of the blocked items (2026-12-07).** After the ~2-hour cap on each:
- **Corruption post (slot 27):** not ported. The spend follows the root-out slider the AI raises while corruption is above 0 (see "Followed up" above), but the post's size comes from the fund allocator (`FUN_140123ae0` / `FUN_140123f70`, the +0x404 pool), whose static reading gives too small an army post (allocator test A1: recruiters 54, treasury 351). Tried: static reading of `FUN_140121220` (minimum and maximum), the slider values in both saves, the allocator port. Needs runtime reads of the funds.
- **Ship building (slot 12):** traced in part ("AI ship building" above): the build needs the navy fund (+0x40c), filled by the same allocator. Not ported, for the same reason.
- **Treasury (397 of 665), recruiting (264 recruit, 156 of the save's 189):** the land fund and its writer, the same allocator.
- **Unrest (474 of 665):** stability matches (654 of 665); the remaining misses are event rolls (see "The remaining unrest misses are rolled events"), which the reference inputs do not hold.

**The allocator, read again (2026-12-07).** `FUN_140123ae0` (surplus): the posts, sorted by priority, each gain min(room to its maximum, BUDGETING_ADJUSTMENT_STEP 0.5 x the top post's maximum, the surplus plus what the posts whose priority x BUDGET_STEAL_THRESHOLD (10) is below its own hold above their minimums); post 1 takes all it can. A post's spending is kept at +0x430 + 4 x index between months; `FUN_140123a20` holds it within the new minimum and maximum when the post is listed. The army's entry (`FUN_14011f780`) first writes the full army upkeep (`FUN_14034a7f0` at slider 1) to +0x440, its slot. `FUN_140123f70` then cuts any deficit from the lowest priority up, by the same step. Adding stealing to the trial allocator (`MERCATOR_BUDGET_ALLOC`, test A2) makes the army post smaller still: Mercator − EU4 army post as a share of income, quartiles -0.20 / -0.10 / -0.01 (A1 -0.17 / -0.03 / 0.00), recruiters 54 (26 of the save's), treasury within 1: 350. Not kept. The trial's priorities (advisors 10, army under 1) let the advisors post take from the army, which EU4's posts on 1445.1.5 do not show, so the priorities as read are still wrong; checking them needs the posts' values month by month (runtime reads).

## Exactness checker (2026-12-09)

`tools/eu4_parity/exact_check.sh <name> <days> <save> [rolls]` runs Mercator for the days a save is past the 1444.11.11 start
(with the save's DLCs and replayed rolls), writes `MERCATOR_EXACT_DUMP` and compares each value with the save's own, rounded
to the save's 3 decimals (`exact_check.py`). It is the main measure of rule parity: a value type may not lose matches.

Baseline (before any rule change; country `base_tax` excluded, see `exact_check.py`):

| value | 1444.11.13 save (2 days) | 1445.2.2 save (83 days) |
|---|---|---|
| province base tax / production / manpower | 3271 / 3271 / 3270 of 3272 | 3263 / 3272 / 3270 of 3272 |
| province local autonomy | 959 of 1334 | 1162 of 1209 |
| country cities / stability / mercantilism | 665 / 640 / 665 of 665 | 665 / 657 / 652 of 665 |
| country raw development | 539 of 665 | 654 of 665 |
| country max manpower / max sailors | 346 / 542 of 665 | 488 / 558 of 665 |
| country prestige / legitimacy | 544 / 539 | 524 / 471 |
| country average autonomy / average unrest | 489 / 1 | 526 / 350 |
| country manpower / sailors pools | 1 / 85 | 20 / 29 |
| country army / navy tradition | 1 / 0 | 3 / 6 |
| country treasury | 0 (284 within 1%) | 0 (289 within 1%) |
| country allies | 22 of 120 | 14 of 478 |
| all compared | 72.8% exact | 78.3% exact |

The 1444.11.13 save differs from Mercator's start where the 1445 save agrees (native raw development 3 against 6, splendor,
unrest), so the 1445 save is the reference for those. Allies: EU4's AI forms alliances in its first months; Mercator's AI
makes none (the AI diplomacy is not ported).

### Tradition in fixed point (exact)

`FUN_1404103f0` works in integers, 1000 = 1.0: decay = max(0, trunc(tradition × decay / 1000)), step = trunc((gain − decay) ×
1000 / 12000), tradition = clamp(tradition + step, 0, 100000) (`FUN_1403571d0`). Mercator's floating point drifted by up to
0.1 in three months. With the integer step and **two steps at setup** (both saves show them: a start of 5 is 4.960 two days
in, before any month tick, and 4.900 on 1445.2.2 after three ticks; the count of two is read from the saves, inferred; the
step is traced), army tradition is exact for 497 of 665 countries on 1445.2.2 (3 before) and 496 two days in (1 before).
Navy tradition two days in: 209 of 278 (0 before).

Open: the remaining army misses are mostly randomly generated start rulers (dice). Navy tradition does not start at
5 + 2 × DIP for every coastal country: the 1444 save has Austria 2.6, the Timurids 2.6, Lithuania 1.5, France 2.7 and Savoy
6.3 (back-computed from the two setup steps), which no skill-based rule gives (Austria and the Timurids have different
DIP). Burgundy and Askikana start at 0 and gain a little by February. Not traced yet.

### Monthly government values in fixed point

The per-country monthly update (`FUN_1402f36c0`) adds trunc(modifier × 1000 / 12000) in integers to legitimacy (0x88,
`FUN_140362d50`), horde unity (0x89, `FUN_140362ac0`), devotion (0x87, `FUN_140362e30`), meritocracy (0x128,
`FUN_14032a3c0`) and absolutism (0x112), each clamped to 0 and its maximum (`preview_fixed_month`). Army professionalism
(0x132) goes through a different, finer number type and stays in floating point. Legitimacy exact on 1445.2.2: 471 -> 481 of
665. The remaining small misses (+0.004 to +0.016) come from legitimacy changes outside the monthly step: two days in,
Castile is already 99.948 and Aragon 98 (not traced).

### Land upkeep in fixed point; the ledger slots in the exactness check

The exactness check now compares each slot of the save's month table (`lastmonthincometable` / `lastmonthexpensetable`) with
`preview_monthly_ledger`. A regiment's upkeep (`FUN_1403c6970`) is integer arithmetic: trunc(cost × 250 / 1000), / 12,
× (1000 + 20 × technology) / 1000 (`FUN_1403c64e0`), × max(100, 1000 + land_maintenance_modifier) / 1000 (`FUN_1403c6650`),
each truncated; the regiments are summed and the slider applied (`FUN_14034a7f0`), as for the fleet. Floating point ran
0.38% over the save for 242 countries (an infantry regiment at technology 3: 0.2208 against 0.220). Army upkeep exact:
120 -> 600 of 665 two days in, 130 -> 473 on 1445.2.2. The cost term `param_6` that `FUN_1403c6970` adds to the
maintenance multiplier (a modifier read through `FUN_140ae7600` for the unit) is taken as 0 (not identified).

Month table, exact on 1445.2.2 after this change: tax 521, production 372, trade 75, gold 658; advisors 648, interest 665,
state 596, army 473, fleet 642, forts 655, missionaries 623, rooting out corruption 655 (of 665).

**Tax: what the month table is not (tested).** `FUN_140a10480` has a monthly flag that multiplies base tax by 0x53 (0.083)
instead of dividing by 12; that path is the tooltip's month line. Booking it drops exact tax from 521 to 4 of 665 on
1445.2.2 (Ulm 1.701 against the save's 1.708 = 20.5 / 12). The function's yearly integer chain (base x trunc(max(0, mods) x
(1000 - trunc(autonomy x 10 / 1000)) / 1000) / 1000, summed with the flat term, then trunc(/ 12)) gives 517 against
floating point's 521. So floating point stays; the remaining tax misses have other causes (England 11.23 against 11.671,
Castile 10.28 against 10.03).

## Rebel factions: progress and uprisings (2026-12-16)

Traced in eu4.exe (rebelfaction.cpp, revolts.cpp). Fixed point: 1000 = 1.0. A faction holds its country (+0x30), its
provinces (+0x168, a list), its progress (+0x148, 0..100000 = 0..100%) and a supporting country (+0x10c, flag +0x113).
A province's faction is province +0x138.

- **Monthly chance** (`FUN_140aa6f60`): 0 for a country with no provinces (+0x1344). Otherwise
  S = sum over the faction's provinces that the faction's country owns of UNREST_REVOLT_FACTOR x unrest, for positive
  unrest (FUN_140a07320, the province unrest with its local_unrest +0x2de4);
  g = S x max(0.5, 2 - S / 25);
  if overextension (country +0xe48) > 1.0: g x= 1 + 2 x overextension;
  g = max(0, g); a supported faction adds SUPPORT_REBELS_EFFECT x (1 + the supporter's rebel_support_efficiency,
  modifier 0xa5);
  chance = min(750, g / 100) per mille.
- **Monthly step** (`FUN_140a9afa0`, from the country update `FUN_1402f36c0` for each faction in country +0xe68):
  skipped on the start date (gamestate +0x1dd0 == +0x1df4). r = rand % 1000 (rebelfaction.cpp line 0x611). If chance > r
  and the block below does not hold: progress += UPRISING_INCREASE (10%), at most 100%. Otherwise, if chance < 1:
  progress -= UPRISING_INCREASE, at least 0. Block: the gamestate's per-country table +0x1d48 (non-zero for human
  players) is non-empty, the country's entry is 0 (an AI), and its last bankruptcy (+0xe00, written by GoBankrupt
  `FUN_14033b770`) + BANKRUPTCY_DURATION years (x 8760 hours) is not past: recently bankrupt AI countries gain no
  progress while a human plays.
- **Rise** (`FUN_140a86000`, from `FUN_1402ee280`; same body as `FUN_140a855b0`): for a country that exists, is not
  REB or the two other special tags, and owns provinces, each faction with progress >= 100% and positive
  `FUN_140aa7230` (the sum of its owned provinces' unrest / 100, positive parts) rises (`FUN_140a85650`).
- **Uprising size** (`FUN_140a85120`): REVOLT_SIZE_BASE (whole part), plus for each province the country owns
  (+0x1338 list) that is not under siege (+0x3f8 < 1, or flag +0x958 & 0x10) and whose faction is this one, with unrest
  > 0 (or a supported faction): the province's rebel size (`FUN_140a86f50` with size 1 and as_if_faction, see
  spawn_rebels). The sum x (1 + military tech x REVOLT_TECH_IMPACT) x (1 + an extra share, 0 here), rounded up, in
  regiments. The provinces are kept sorted by unrest.
- **Uprising** (`FUN_140a85650`): every province of the uprising gets the recent-uprising modifier for
  RECENT_UPRISING_IN_MONTHS x 30 days (`FUN_1409f9de0`). Then until the regiments are spent: pick the province with
  the highest development (base tax + production + manpower) + rand % (development / 2) (revolts.cpp line 0x95),
  remove it from the list, raise an army there (`FUN_140a87300`) of the rebel size for size 3 (`FUN_140a86f50`,
  rounded up), or all the rest when it is the last province or the rest would be below REVOLT_SIZE_BASE. Then the
  player is told (REVOLT message, "revolt" sound) and progress drops by its own value, to 0.
- **A province's faction** (`CalculateRevoltRebelFaction`, `FUN_140a255d0`, from the monthly province update
  `FUN_1409f35c0`): kept while its unrest is >= 0 and its faction's progress is above 20%; otherwise
  `GetMostLikelyRebel` (`FUN_140a93950`) picks the type with the highest spawn_chance (deterministic, strict >: the
  first on a tie), with ROOT the province. The matcher `FUN_14076bfc0` joins an existing faction of the same type
  and key (mode +0x2cc: 0 one per type; 1 per target tag (nationalists) or culture; 2 per religion) or makes one.
  Empty factions are dropped.
- **Nationalism tag** (`CalcNationalismTag`, `FUN_140a91470`): candidates are, when the province's culture is not the
  owner's primary culture, the countries in the gamestate's per-culture list (+0x2628, indexed by the province's
  culture; existing countries only, as the 1445 save's targets show) whose capital (+0x14bc, else +0x14d4, else
  +0x14b8) is on the province's continent (+0x560), plus every country with a core on the province; never the owner, its overlord or the special tags. Each candidate whose primary culture is in the
  province culture's group scores 10,000, +50,000 when it is the culture's `primary` tag, +10,000 when it exists
  (+0x1344, or tag type 7), +100,000 for the province's culture (else +50,000 for its group), +100,000 for the
  province's religion (else +50,000 for its group), +200,000 for a core on the province and +99,000 when the province
  is its capital. The highest score wins (strict >), and only if the candidate's revolt trigger holds for the province:
  country +0x2190, set by `FUN_140285220` from common/revolt_triggers (a tag block of triggers; a second block for a
  tag is reported as "Duplicate revolt trigger"), evaluated with the province as scope.
- **Compared with eu4.exe** (France 1445.2.2 save, Mercator from 1444.11.11 with the same DLCs): 2,288 of 2,472
  provinces in a faction of the same country and type (before the nationalism tag scoring above).
- **The type order on ties is not the file order.** GetMostLikelyRebel keeps the earlier type on a tie (`iVar9 <= iVar8`)
  in the order of the type database's vector (`FUN_140a929f0`: a 511-bucket hash table plus a vector at +0x10, filled
  in insertion order). Ties in Mercator's 1445 run show EU4's choice (province counts): anti_tax over heretic 32 to 0,
  anti_tax over noble 2 to 0, noble over nationalist 32 to 1 (Ming's Chinese-group provinces: nationalist 10 x 3 x 0.4
  = noble 1 x 3 x 2 x 2 = 12). Alphabetical file order puts nationalist before noble, so the list is not in file order;
  the loader was not traced (types named in common/ files loaded earlier do not explain it: heretic is named in
  estate_agendas, anti_tax in no common/ file). Mercator keeps file order, so these 66 Ming provinces get nationalists.
  The tie also supports the inferred empire rule (rank 3 accepts its culture group): without it Ming's nationalist
  weight would be 30 and beat noble in any order.
- **Open:** the type database's insertion order; demands, leaders and support rebels are not traced.
