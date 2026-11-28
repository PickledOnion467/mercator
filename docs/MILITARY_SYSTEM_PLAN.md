# EU4 military system: plan

Goal: EU4's full land and naval military gameplay in Mercator, driven by the installed EU4 rules: recruiting, armies on the map, movement, battles, sieges, attrition, reinforcement, navies and the live Military page.

## Where Mercator starts (2026-11-27)

- **No simulation runs.** The clock advances only `current_date` (`advance_module_day`, `game_module.hpp`). Mercator registers no tick hooks, and `state::single_game_tick` is never called. There is no EU4 economy, manpower pool, war state or AI.
- **The engine's Victoria II military code (`src/military`) can't be reused as it is.**
  - It takes `sys::state` with V2 dcon ids.
  - Its regiments are backed by pops.
  - Its costs are commodity bundles.
  - Its wars use V2 CBs, war goals and mobilisation.
  - Its structure (movement, then battles, then sieges, then attrition per tick) is a useful reference, not a base.
- **Already imported:**
  - each unit's type and group, the tech group, and the technology list with its modifiers;
  - `historical_units` (display names only);
  - fort levels and garrisons;
  - province base manpower;
  - start-date leaders with pips;
  - historical wars (SDK `HistoricalWar`);
  - province army and port positions;
  - adjacencies (`map/adjacencies.csv`);
  - the 3D unit rigs, which are validated but never drawn.
- **EU4 rule data on disk:**
  - `common/units`: 329 files with pips.
  - `common/technologies/mil.txt`: discipline, tactics, morale and combat width by level.
  - `common/defines.lua` NMilitary: 337 values (battle and siege phases, dice, width, attrition, manpower, reinforcement).
  - `map/terrain.txt`: movement cost, defence and supply limit.
  - `common/static_modifiers`.
- **Not on disk:** EU4 has no `history/units`. The game generates its starting armies. Your EU4 saves (`Documents/Paradox Interactive/Europa Universalis IV/save games`) hold real armies and can be used to calibrate.

## Ground rules

- Every rule comes from the installed files or is measured against your EU4. Anything inferred is marked, and the "-" placeholders stay until their value is real.
- **Simulation state lives in a Mercator `eu4_military` store, not in V2 dcon tables:** countries, armies, regiments, navies, ships, battles, sieges and wars. It is saved through `preview_save`, and each phase extends the format.
- **Tests:** each phase adds synthetic tests that check rules against hand-computed results, and installed-data tests (for example, one battle checked step by step against EU4's formula).

## Phases

1. **Daily simulation and military data.**
   - Register daily, monthly and yearly tick hooks on the clock.
   - Read unit pips and kinds, military tech modifiers per level, NMilitary defines and terrain military values into typed structures.
   - Per-country derived values, from EU4's formulas and defines: manpower maximum and monthly recovery, land and naval force limits, discipline, tactics, morale, combat width and unit power.
   - The Military page shows these instead of "-".
2. **Treasury, for upkeep and recruit costs.**
   - EU4 charges ducats for regiments and maintenance. Either a minimal monthly income (tax, production and trade from EU4's formulas), or costs shown but not enforced until the economy exists.
   - **This needs your decision.**
3. **Armies and navies on the map.**
   - Regiments and ships, the army and navy stacks, and starting armies (a rule from force limits, checked against your 1444 saves).
   - EU4's animated unit models and counters drawn at province army and port positions.
   - Selecting a stack, plus the army panel.
4. **Recruiting and reinforcement.** Recruit regiments and ships in owned provinces with build time, manpower and sailors, and money from phase 2. Monthly reinforcement draws on the pool; manpower and sailor recovery.
5. **Movement.**
   - Province graph from adjacencies and straits.
   - Path finding with EU4 movement days (base speed, terrain cost, modifiers).
   - Zone of control from forts, movement orders and the movement arrows.
   - Embarking onto and landing from transports.
6. **Wars.**
   - The 1444 historical wars.
   - Declaring war, with its basic requirements, alliances and call-to-arms as data allows.
   - Military access.
   - War score from battles and occupation. Peace treaties come later.
7. **Land battles.**
   - EU4's model: alternating fire and shock phases every `DAYS_PER_PHASE`, dice and pips, discipline, tactics, combat width and flanking, the back row, morale damage, casualties, retreat and stackwipe, terrain and river-crossing penalties, and generals.
   - The battle window and battle results.
8. **Sieges and occupation.**
   - Siege phases every `DAYS_PER_SIEGE_PHASE`, dice with artillery, blockade, garrison, walls breached and the surrender table, plus assaults.
   - The controller changes, using the existing occupation colouring. Unfortified provinces are occupied directly.
9. **Attrition and supply.** Monthly attrition from the supply limit (terrain, development, buildings), sieges, and coast and sea; siege disease; the looting days.
10. **Navies.** Naval battles (hull, cannons, morale, galleys in inland seas), blockades, sea zones and port repair.
11. **AI.** Basic AI movement, recruiting and sieging, so wars progress.
12. **Live UI.** Military page values, the macro-builder, the outliner army list, and province panel garrisons and sieges.

Phases 1-2 are the foundation. Phases 3-5 make armies real objects. Phases 6-9 make wars playable on land. Phases 10-12 complete it.

## Calibration data and the income finding (2026-11-27)

Your save `England1444_11_13.eu4` (Documents/Paradox Interactive/Europa Universalis IV/save games) is a plain-text zip, two days after the 1444 start. It is ground truth for every country and province:
- each country's `ledger` income and expense tables (France: tax 8.273, production 8.111 a month);
- treasury, `manpower`/`max_manpower` (France 11.77 of 33.97 thousand), sailors and army tradition;
- `land_maintenance`, technology levels;
- EU4's generated starting armies and navies, each regiment with type, home province and morale (France: "Armée royale" at Paris);
- each province's base development, `local_autonomy` (stored only when non-zero), cores, city status and garrison.

**Tax is not a minimal formula.** For the 613 countries with income, monthly tax divided by Σ base_tax × (1 − autonomy) / 12 ranges from 0.8 to 2.4. The median is 1.18; France 1.13, Castile 0.96, Sweden 1.55. The spread comes from EU4's country and province modifiers: ideas and traditions, government reforms, estates, advisors, ruler, buildings, stability and events. Static values alone (cores, cities) cannot reproduce it. Income that matches EU4 therefore needs a modifier system that adds up every source per country and province, calibrated against these ledger values.

## Start economy in Mercator (2026-11-28)

`eu4_preview_economy.hpp` computes each owning country's start-date economy at import, from the installed rules and the formulas calibrated in `tools/eu4_calibration`:
- monthly tax and production;
- maximum manpower and monthly recovery;
- land and naval force limits.

**Country modifiers** (`preview_country::start_modifiers`) are the static `all_nations` and `base_values`, national traditions (no ideas unlocked at the start), the starting government reforms, and every technology level up to the group's start level. The static `all_nations` is the source of the flat national tax (`global_tax_income = 12`) the calibration had fitted. `subject_nation` (−6 tax income) is left out, because applying it made the 1444 appanages 24-31% low. Province rules now keep every numeric modifier of buildings, static modifiers and event modifiers, and manufactories carry the shared `manufactory` building.

`MERCATOR_ECONOMY_DUMP=<file>` (interface mode) writes the values. Against the vanilla 1445.2.2 save:

| Value | Median error | Within 1% | Within 5% |
|---|---|---|---|
| Max manpower | 0.00% | 485 of 665 | 577 |
| Tax | 2.8% | 169 | 449 |
| Production | 6.5% | 28 of 157 | 67 |

France: tax 8.50 (save 8.70), production 4.15 (4.24), naval force limit 16.8 (live 16). Its land force limit is 31.2 against the live 35, which is open: France's five appanages add nothing.

**Interface:**
- The Economy page's Taxation and Production values and the Military and Diplomacy pages' land and naval force limits are bound.
- The economy income list was widened from 180 to 230. Its values (x 170-224) were clipped, which had hidden every income value since the page rebuild.

**Not modelled yet:**
- autonomy at the start;
- estates, the HRE, events and advisors at the start;
- the treasury and the current manpower pool. In the 1444 save these depend on EU4's generated starting armies: large countries hold 15-35% of their maximum manpower, small ones about 93%. So they wait for phase 3.

## Armies, movement, battles and the troop interface (2026-11-28)

**Starting forces** (`eu4_preview_military.hpp`): each owning country gets `STARTING_ARMY_SIZE` (0.75) of its land force limit in regiments and `STARTING_FLEET_SIZE` (0.9) of its naval force limit in ships. They sit at the capital and the next most developed provinces, with EU4's army and fleet names. The infantry/cavalry split and armies of up to 15 regiments were measured in the 1444 save; EU4's own split is compiled in. France has 23 regiments (save: 25) and England 29 (save: 27).

**Land quality**: morale from technology (2.0 at level 0, +0.5 at levels 3 and 4) times percentage bonuses, discipline, military tactics `(0.5 + tech) x discipline`, combat width, and fire and shock per unit kind.

**On the map** (`world_preview_mesh_win.hpp`):
- Each army is drawn with its owner's culture unit model at the province's army position (positions.txt), in the owner's country colours.
- The model plays EU4's own clips: idle, walk while marching (sliding between army positions and facing where it goes), attack in battle and retreat.
- In battle the two sides stand apart and face each other on the east-west axis. EU4 uses a battle line, so this is an approximation.

**Gameplay** (`eu4_preview_military_sim.hpp`), daily on the calendar:
- Left click an army to select it (only while playing a country; in country selection a click picks the country). Right click a province to march there along the shortest land route.
- Entering a province held by an enemy at war starts a battle.
- Battles alternate fire and shock every `DAYS_PER_PHASE` with `COMBAT_DICE_SIDE` dice. Each regiment deals `15 + 5 x (die + offensive pip - defensive pip)` times its strength, its fire or shock multiplier and discipline, over the defender's tactics. Damage grows by `WAR_LENGTH_DAMAGE_MODIFIER` each day, and deployed troops lose `BATTLE_DAILY_MORALE_DAMAGE` each day.
- The side out of morale or men loses and retreats to a neighbour the enemy does not hold.

**Interface** (`campaign.gui`):
- The troop panel (EU4's `GFX_unitpanel_bg`) shows the army name, status ("Marching to Bordeaux, next Orleanais in 9 days", "Fighting at Bordeaux", "Retreating from Bordeaux") and the infantry, cavalry and artillery counts. It also shows men, morale against the maximum, discipline, tactics and combat width, plus each regiment's men and morale.
- The ledger's Military page (its bookmark or the Military button) lists every nation's regiments, ships, maximum manpower, land force limit, morale, discipline and tactics.

**Check:** `MERCATOR_ARMY_STUDY=183 MERCATOR_ARMY_PANEL=1` (interface mode) captures Paris's army, the panel and the military ledger. It then declares a war on England, marches the Armée royale on the nearest English army and captures `-march`, `-battle` and `-after`. The report lists the battle days and the losses. In the current run, the French army met England's at Bordeaux on day 54, lost after 34 days, and lost 11,550 men against 6,859.

**Morale and army tradition:** starting army tradition is 5 + 2 x the ruler's military skill. Every country in the 1444 save with a ruler takes one of these values; France has 11.07 two days in. The `army_tradition` static modifier gives +25% land morale at 100. With it, starting regiment morale matches the 1444 save to a median of 0.54% (399 of 665 countries within 1%, 516 within 3%; before, the median error was about 3%). France has 2.58 against 2.78; its remaining gap and the other outliers (Austria +12%, Arles +20%) come from sources not modelled yet (ruler personalities, events).

**Unit counters:** EU4's `unit_mapicon` (interface/mapicons.gui) sits under each army and fleet. It shows the owner's shield, the `Unit_Panel_bg` plate with the strength in thousands (ships for a fleet) in Arial, and a vertical morale bar. The plate's magenta field is recoloured: green for the player's own stacks, red for enemies at war, grey otherwise. The colours are from play, not files. A gold edge marks the selected stack. Stacks in the same province stand 3 texels apart, and their counters step down.

**Fleets:** ship models come from `gfx/entities/ships.asset`, named after the unit (early_carrack, cog, barque, galley). A fleet shows its first, strongest ship and plays that ship's idle, walk and attack clips. A docked fleet rides at its province's port; at sea it uses the sea zone's unit position. The soft ground shadow is limited to the flag cloth, because on layered models (sails, soldiers) its blended samples stacked into solid black.

**Monthly** (`preview_advance_military_month`, on the 1st):
- regiments outside battle refill `MONTHLY_REINFORCE` (10%) of their strength from the owner's manpower pool;
- morale recovers `MORALE_RECOVERY_SPEED` (15%) of the maximum, +5% in controlled territory;
- pools refill with the monthly manpower recovery.

The pool starts full. That is an approximation: EU4's 1444 pools, which depend on its generated armies, range from 15 to 93% of the maximum.

**Sieges** (`preview_advance_sieges`, daily):
- An army standing in a province controlled by an enemy at war besieges it if it has `SIEGE_FORCE_NEEDED_MULTIPLIER` (3) times the garrison (fort level x `GARRISON_SIZE`).
- Every `DAYS_PER_SIEGE_PHASE` (30) a d14 is rolled. A 1 is disease (`SIEGE_DISEASE_IMPACT`, 5% of the besiegers). A 14 breaches the walls (up to `MAX_BREACH`). Other rolls raise the status bonus by 1 to 3; the mapping of rolls to EU4's shortages and desertion is an approximation.
- Besiegers lose `SIEGE_ATTRITION` (1%) each phase.
- Roll + bonus + breaches - fort level reaching `SIEGE_WIN` (20) takes the province, and the map shows the occupation.
- Unfortified provinces fall after one phase. Assaults are not modelled.
- The troop panel shows "Besieging Maine · phase 1, day 10/30 · status +0".

The study's siege run: a second French army marched into Maine and took it on day 76, march included.

**Open:**
- **Battles last too long.** 34 days at about 95% losses, against EU4's usual week or two, with the loser breaking on morale well before that. EU4's casualty and morale damage formulas are not in the installed files. The 1.34 developer diary confirms only that the 1% daily morale loss uses the other side's average maximum morale.
- Attrition from supply limits is not modelled; EU4's supply formula isn't in the files either.
- No recruiting, naval combat, assaults, generals in battle or AI.
