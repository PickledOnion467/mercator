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
- An army standing in a province controlled by an enemy at war besieges it if it has `SIEGE_FORCE_NEEDED_MULTIPLIER` (3) times the garrison: fort level x `GARRISON_SIZE` x (1 + the controller's `garrison_size`) (eu4.exe FUN_140a0e860). The fort level is the province's real one (fort buildings, `capital_city` and modifiers), no longer the map's 1 - 4 model tier.
- Each `DAYS_PER_SIEGE_PHASE` (30) a phase, ported from eu4.exe combat.cpp (FUN_14023fce0, 2026-12-11):
  - bonus (FUN_140240db0) = siege status + the general's siege pips + breaches + artillery − fort level, + max(0, (the besieger's best fort level − max(2, level)) / 2) for an obsolete fort, + 1 while the garrison is below half, + the coastal term (FUN_140243440): when the controller is the rebels or can have ships (FUN_14036d0b0, eu4.exe's "no ships" test), a coastal fort that is not blockaded −2 (−1 when the rebels besiege), a blockaded one the besieger's `siege_blockade_progress` + its admirals' siege pips;
  - artillery (FUN_140242bd0): the besiegers' artillery regiments (strength) x (1 + `artillery_level_modifier`) / (level / 2 + 1), at most `artillery_levels_available_vs_fort` (5, static `base_values`), at least 1 when above 0;
  - a d14; total = roll + bonus, 99 when the garrison is below `SIEGE_GARRISON_SURRENDER`; a 1 that would win counts as 2;
  - 1: disease (`SIEGE_DISEASE_IMPACT`, 5% of the besiegers). Otherwise a breach when artillery / 2 + roll + obsolete / 2 ≥ 14, breaches < `MAX_BREACH` and the total does not win (+1 breach, status +2, garrison −5%); else, with the total above 4: below `SIEGE_WIN` − 8 supplies shortage (status + `SIEGE_BONUS_SUPPLIES_SHORTAGE`, garrison −1%), − 6 food (+`FOOD`, −3%), − 4 water (+`WATER`, −5%), below `SIEGE_WIN` desertion (+`DEFENDERS_DESERT`, −10%), at `SIEGE_WIN` the fort falls;
  - the status stays within 0 and `SIEGE_MEMORY` + the besieger's best fort level x `SIEGE_MEMORY_SCALED` (FUN_14023ca20).
- The besieger's best fort level (country +0x2020) is taken as its highest owned fort level. Not ported: the phase length's terms (FUN_140242340: siege ability, fort defence and the leaders' difference), the second artillery cap read from the army's own modifiers, a garrison and status kept by the province between sieges.
- Besiegers lose `SIEGE_ATTRITION` (1%) each phase.
- Unfortified provinces fall after one phase. Assaults (through a breach) use the `ASSAULT_*` defines; how they combine is still Mercator's approximation.
- The troop panel shows "Besieging Maine · phase 1, day 10/30 · status +0".

The study's siege run: a second French army marched into Maine and took it on day 76, march included.

**Battle calibration (2026-11-28):** the 1577 save records 2,953 battles with sizes, losses and winners. In its 363 evenly matched land battles (both sides over 5,000 and within 1.5x, not stackwiped), the loser loses a median 38% of its men and the winner 21%. Morale damage now rolls the same die against the morale pips (offensive_morale against defensive_morale) and scales with the attacker's maximum morale over 540, without the fire or shock multiplier. In a 15-against-15 battle at technology 3 that gives about 14 days, with the loser losing 42% and the winner 33%. The study battle went from 34 days to 19. Winners still lose too much.

**Generals:** the start-date generals lead the first land armies and the admirals the first fleets. The side whose best general has more fire (shock) pips adds the difference to its fire (shock) rolls.

**Recruiting:** the province window's recruit button opens a chooser for infantry, cavalry and artillery. A regiment costs `*_REGIMENT_MANPOWER_COST` (1,000 men) and takes `*_TIME` (60, 90 or 120 days). The ducat cost (`*_COST`: 10, 25, 30) is shown but not charged, because there is no treasury yet. A finished regiment joins an idle army of its owner in the province, or forms a new one. The queue count is shown in the province window.

**Naval battles:** fleets meeting enemy fleets fight. The engagement width is `NAVAL_BASE_ENGAGEMENT_WIDTH` (5), with heavy ships taking `HEAVY_SHIP_COMBAT_WIDTH` (3). Damaged losing ships are captured at `CAPTURED_SHIP_STRENGTH` and `CAPTURED_SHIP_MORALE`. The damage scale comes from the save's 38 evenly matched naval battles: the loser loses a median 33% of its ships (save 36%), the winner 17% (save 0%). It's an approximation, and the winner's losses are too high.

**AI:** monthly, an idle army of a country at war (not the player's) attacks the nearest enemy army it outnumbers within 12 provinces, or else marches on the nearest enemy-held province to besiege it. In the study, England's AI took a French province within three months. This is a placeholder for EU4's AI.

**Troop panel, rebuilt on EU4's own panel:**
- The card is `unitpanel_card.gui`'s `unitpanel` at (x + 20, y + 191).
- The regiment window is `unitpanel_main.gui`'s `single_unitpanel` at (x + 23, y + 261).
- The selection bar is `multi_unitpanel`.
- Both origins were measured against the live game's panel for the Armée royale at 3440x1440. Every element checked lands within 3 pixels.
- EU4 picks textures by army professionalism; at 0 they are `GFX_unitpanel_bg_ap1`, `GFX_regiment_bg_ap1` and the rank icon `GFX_pa_rank_0`. The card's unit icons are drawn at `scale = 0.6`.
- The morale bar uses EU4's 10x39 green texture, cropped by a new `mercator_progress` layout property.
- Regiments are named after their home province ("Paris's 1st Regiment"). Mercator assigns homes from the owner's provinces in turn, most manpower first. That's an approximation: EU4's assignment is compiled in, and France's live list reads Paris, Reims, Chartres, Haut-Poitou.
- Rebel suppression is 0.25 per regiment, up to 5 (`INF/CAV/ART_SUPPRESSION`, `MAX_REBEL_SUPPRESSION`); the live panel shows -3.50 for 14 regiments.
- The map counters write strength as EU4 does ("14k").
- Buttons for orders Mercator does not simulate are dimmed and explain themselves.

**Selecting armies (2026-11-28):**
- A plain click selects an army only when it lands on its counter's plate or on the soldier itself, and only when unit models and counters are drawn (close in). Anywhere else, including the rest of the province the army stands in, the click selects the province.
- A left drag draws EU4's selection box and selects every army of yours whose ground point is inside it. The selection bar reads "N Armies", and a right click marches them all.
- EU4's `selection` ring (gfx/entities/mapitems.asset) lies under each selected army, drawn with a new alpha test for transparent map items.
- The study checks a click beside the soldier (Paris), a click on the counter (the Armée royale) and a box around it.

**Country unit models:** a country's own entity (`FRA_INFANTRY_1`; 91 countries have one) comes before its graphical culture's, so France's soldiers wear the blue tabard with fleurs-de-lis, as in the live game. Next to the selection ring, EU4's soldier still stands about 1.3x taller than Mercator's, while both use the bindings' scales (0.5 and 0.7). The difference is not in the installed files.

**Treasury and shipbuilding:**
- The treasury starts at 47.4 + 0.19 x monthly tax and production, a fit to the 1444 save (median error 7.7%).
- Each month it gains tax and production and pays land upkeep: unit cost (10, 25, 30) x `LAND_MAINTENANCE_FACTOR` (0.25) / 12 x (1 + `LAND_TECH_MAINTENANCE_IMPACT` x military technology). That matches the save's land maintenance: France 7.84 (7.817), England 8.28 (8.257), the Ottomans 9.05 (9.028).
- Naval upkeep didn't fit one factor across countries, so it is left out. So are trade, advisors and state upkeep.
- Recruiting now charges ducats. The province window's build-navy button builds heavy ships, light ships, galleys and transports with `*_COST` and `*_TIME` (50, 20, 10, 12 ducats; 730, 365, 365, 365 days) in coastal provinces. Sailors are not modelled.
- The top bar shows the treasury and manpower.

**Supply, attrition and movement, measured in the live game (2026-11-28):** with the Armée royale selected, I hovered EU4's provinces and read their tooltips, with your permission and without changing the game.
- **Supply limit:** 6 + terrain supply_limit (map/terrain.txt) x (1 + 0.02 per development point), x 1.29 in the owner's own land.

  | Province | Mercator | EU4 |
  |---|---|---|
  | Paris | 24.8 | 25 |
  | Reims | 23.0 | 23 |
  | Chartres | 23.0 | 23 |
  | Troyes | 22.3 | 22 |
  | Nemours | 19.4 | 20 |
  | Blois (Orléans) | 15.8 | 15 |
  | Caux (England) | 18.4 | 27 |

  Caux isn't explained by the fit, and seasons and buildings are not modelled.
- **Attrition:** an owner's regiments in a province weigh against its supply limit. Over the limit, each regiment loses 10% x (weight / limit - 1) of its strength a month, up to `max_attrition` (5%). The slope is an approximation, because EU4's formula is compiled in. The troop card shows the attrition, and its tooltip shows the supply and weight.
- **Movement:** days per step = distance in texels x 0.253 x the destination terrain's `movement_cost` / unit speed. From Paris, EU4's arrival dates give Chartres 6 days (Mercator 6.5), Nemours 6 (5.6) and Reims 9 (8.9). Before, Mercator's marches were about 30% too slow.

**Sailors:** maximum sailors are 60 per development point in ports (the development static modifier's `local_sailors`) x (1 + `local_sailors_modifier`), plus `global_sailors`. Against the vanilla 1445 save that gives a median error of 1.3%, with 137 of 282 countries within 1% (Venice is 42% low: its bonuses are not modelled). The pool refills over `MAX_SAILORS` (10) years, at least `MIN_MONTHLY_SAILORS` (5) a month. Ships cost `*_SAILORS_COST` (200 heavy, 50 others). The pool starts full (approximate), and the top bar shows it.

**Assaults:** besiegers can assault through a breach from the troop card's assault button. Each day, garrison losses are `ASSAULT_DEFENDER_LOSS` x the usable attackers (up to `ASSAULT_WIDTH_LIMIT` x the full garrison) x (d10 + `ASSAULT_DICE_MODIFIER` x breaches) / 10, and attacker losses are `ASSAULT_ATTACKER_LOSS` x the garrison x d10 / 10. The fort falls under `SIEGE_GARRISON_SURRENDER`. The defines are EU4's; how they combine is my approximation.

**Blockades:** enemy fleets in the neighbouring sea zones blockade a coastal province by (total sail speed / `BLOCKADE_FACTOR`) / development, up to full. A fully blockaded province recruits 20% slower (the `blockaded` modifier). Sieges against it get +1, which is from EU4's siege tooltip, not the files.

**Winners' losses:** both kinds of damage now scale with the attacker's current share of its maximum morale, so a breaking side hurts its opponent less. In the 15-against-15 calibration battle, the loser loses 37.7% and the winner 20.0% (1577 save: 38% and 21%). Naval: loser 33% (36%), winner 8% (0%). Battles last longer: about 20 days in the calibration battle and 40 in the study's uneven one, against EU4's usual week or two.

**Battle length:** both kinds of damage are multiplied by 1.5, a tuning factor rather than a value from the files. The even calibration battle now lasts about 13 days, within EU4's usual one to two weeks; the saves record no durations. Losses stay close to the save: the loser loses 40% and the winner 18% (save 38% and 21%). The study's uneven battle at Bordeaux took 23 days.

**Assault, tested:** the study besieges the nearest English fort with France's strongest army, opens a breach and assaults. A level-1 fort with 1,000 defenders fell in 5 days, and the attackers lost 1,470 men. The troop card shows the assault button.

**Soldier size:** units are drawn 1.2 times larger. Measured against province-name letters, EU4's soldier at Paris is 3.9 letters tall and Mercator's was 3.3, while the selection rings agreed within 6%. Now soldier to ring is 1.33 here against 1.3 in EU4.

**Supply limit, refit (2026-11-28):** the static modifiers add up, so the supply limit is (6 + terrain supply_limit) x (1 + the supply_limit_modifier sum). The sum is development 0.02 a point, `coastal` 0.5, climate (tropical -0.3, arid -0.2, arctic -0.4) and winter while it lasts (mild -0.1, normal -0.2, severe -0.3, from 1 December to 28 February per map/seasons.txt). France's own provinces need a further +0.2, measured but with no source found in the files.

| Province | Mercator | EU4 |
|---|---|---|
| Paris | 25.0 | 25 |
| Reims | 22.7 | 23 |
| Chartres | 22.7 | 23 |
| Troyes | 21.8 | 22 |
| Nemours | 19.6 | 20 |
| Blois | 15.7 | 15 |
| Caux | 26.2 | 27 |

Caux is coastal, which the first fit missed: it was 18.4.

**AI, extended:** each month, a country at war below its land force limit raises a regiment in its capital while it has the manpower and ducats. Armies under half strength wait in their own land to reinforce. Siege targets next to a stronger enemy army are skipped. It is still far simpler than EU4's AI: no alliances, war goals or naval planning.

**Open:**
- Battles run long (about 20 days when even).
- Recruiting charges no ducats, and there is no shipbuilding.
- No selection ring on the ground under the selected army.
- The AI is a placeholder.
