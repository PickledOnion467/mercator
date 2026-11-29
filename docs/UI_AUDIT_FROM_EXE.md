# Menu audit against the EU4 executable (2026-11-28)

## Method

The EU4 code looks up interface widgets by name. Every widget name from `interface/*.gui` that also appears as a string in `eu4.exe` is one the game fills in, shows or hides at run time. Some names are generic (`close`, `background`), so the counts run high. Per window:

| Window | Named widgets | Driven by the exe |
|---|---|---|
| top bar | 71 | 62 |
| province view | 588 | 451 |
| unit panel (main) | 104 | 101 |
| unit panel (card) | 80 | 76 |
| country military view | 171 | 154 |
| ledger | 73 | 58 |
| map icons | 120 | 110 |
| siege window | 68 | 63 |
| combat window | 79 | 78 |
| outliner | 33 | 32 |

Mercator's `campaign.gui` has 1,528 named widgets:
- 461 **live** (bound to data or wired to an action);
- 138 **dimmed** as not simulated;
- 170 showing a **"-" placeholder**;
- 759 **static** (art, labels).

This audit goes through the placeholders and dimmed controls and sorts each into one of three groups:
- **A:** Mercator can show it now. The value is already computed, or follows from a rule recovered from the exe.
- **B:** it needs one more formula traced in the exe.
- **C:** it needs a game system Mercator doesn't have.

## A. Can show real values now (done 2026-11-28)

49 widgets are now bound:
- **Military page:** the costs, combat ability, fire and shock of land units; costs, combat ability and counts of ships; army/navy against force limits; tradition, morale, discipline, tactics and combat width.
- **Economy page:** Army Maintenance.
- **Province window:** supply, manpower, sailors, both force limits, tax, production and their sum, and the naval queue.
- **Subject rows:** army size.
- **Diplomacy page:** manpower.

Deliberately left as "-": the Economy page's income total and shares, because trade and the other incomes are not simulated and a partial total would mislead; and ships' fire and shock. The province window's total is labelled as tax and production only.

The original list:

### Country window, Military page (62 placeholders and dimmed controls; most are A)

| Widget | Value | Source |
|---|---|---|
| `military_infantry/cavalry/artillery_fire`, `_shock` | the country's fire and shock values per unit type | technology plus modifiers, as used in battle |
| `military_*_cost` | 10 / 25 / 30, and ships 50 / 20 / 10 / 12 | NMilitary `*_COST` |
| `military_*_count` | regiments and ships of each type | Mercator's armies |
| `military_army_tradition_value` | starting tradition, 5 + 2 × ruler military skill | calibrated on the 1444 save |
| `military_land_morale_value`, `military_naval_morale_value` | maximum morale | computed |
| `military_discipline_value`, `military_military_tactics_value`, `military_combat_width_value` | computed | used in battle |
| `military_army_label`, `military_navy_label` | army and navy totals | armies, fleets |

`military_*_power` (combat ability) is 0 at the start, so it can show 0.

### Country window, Economy page

| Widget | Value | Source |
|---|---|---|
| `economy_expenses_listbox_8_value` (Army Maintenance) | land upkeep | exact against the 1444 save: France 7.84 against 7.817 |
| `economy_incomes_total` | tax + production | trade and the rest are B or C |
| `economy_incomes_listbox_0/1_share` | each one's share of what is known | |

### Province window

| Widget | Value | Source |
|---|---|---|
| `military_supply_value` | the supply limit, integer part | exact against seven live tooltips |
| `military_manpower_value` | 250 × base manpower × (1 + local modifiers) | the economy's manpower rule |
| `military_sailors_value` | 60 × development in ports × (1 + local sailors modifier) | the sailors rule |
| `land_force_limit_value`, `naval_force_limit_value` | 0.1 × development (naval: coastal only) | the economy rule |
| `income_tax_value`, `income_production_value`, `income_total_value` | the province's share of the country's tax and production | computed per province |
| `queue_naval_value` | ships being built here | Mercator's build queue |

### Other windows

| Widget | Value | Source |
|---|---|---|
| Subjects page `subjects_row_armysize*` | each subject's regiments | Mercator's armies |
| Diplomacy page `diplomacy_manpower_value` | the selected country's manpower pool | |
| Troop card `army_card_siege` | the siege bonus from artillery | EU4's siege ability; needs B to name the exact rule |

## B. Needs one more formula from the exe

| Widget | What to trace |
|---|---|
| Troop card `army_card_loot` | looting capacity |
| Province window `defensiveness_value` (fort defence) | fort defence |
| `warscore_value` | war score cost (peace deals) |
| Military page `military_defensiveness_value`, `military_siegeability_value`, `military_ship_durability_value`, `military_naval_engagement_value`, `military_cavalry_ratio_label` | country modifiers; cavalry ratio uses `INSUFFICIENT_SUPPORT` |
| Economy page `economy_expenses_listbox_1_value` (State Maintenance) | the `STATE_MAINTENANCE_*` defines exist; the formula is in code |
| Economy page `economy_expenses_listbox_9_value` (Fleet Maintenance) | **done 2026-11-28**: a factor per ship type, traced (see EU4_DECOMPILED_RULES.md) |
| Economy page `economy_expenses_listbox_4_value` (Fort Maintenance) | **done 2026-11-28**: 1 a month per fort level, exact for 128 of 154 countries |

## C. Needs a system Mercator doesn't have

Not simulated:
- trade income and tariffs;
- vassal income;
- advisors and interest;
- war exhaustion and war taxes;
- monarch power (`mil_value` in the realm HUD, developing a province);
- leader recruitment;
- mothballing forts;
- mercenaries;
- army orders: forced march, attach/detach, consolidate, split, conform to template;
- native and colony actions.

These stay dimmed. Unit panel buttons the exe shows only in some states (for example "attack natives" only in native land) should be hidden rather than dimmed when they don't apply. Mercator currently shows all of them.

## Windows and map elements the game drives that Mercator lacks

- **Siege window (`siege.gui`): built 2026-11-28.** EU4's layout and art, shown while the selected army besieges:
  - the town picture, with breach and assault art;
  - defender and attacker shields, garrison, fort level and regiments needed;
  - the status icon;
  - the modifier row: progress, leader siege pips, artillery, blockade, fort, breach and last roll;
  - the chance to take the fort at the next roll;
  - the besiegers' units, morale and attrition, and the assault button.

  Still "-": fort defence and garrison morale (not simulated). The regiment list in the troop panel hides while it is open, so both stay readable.

  The original note on this window: garrison, fort level, breaches, the siege roll and its modifiers (artillery, leader, blockade, progress), chance per phase, regiments needed, and the assault and barrage buttons. Mercator has all of that data now (sieges, breaches, blockades, assaults) but only shows a status line on the troop card.
- **Combat window (`combat.gui`): built 2026-11-28.** EU4's layout and art, shown while the selected army fights a land battle:
  - the battle name, the terrain picture, the phase (fire or shock) and its day, and combat width;
  - per side: the shield, the best general with pips, the morale bar (the average share of maximum morale), discipline, maximum morale, tactics, and men by type;
  - the modifier row: the phase's die and the general's bonus;
  - the regiment counters, with each line nearest the phase strip and the second row beyond it.

  Not yet: naval battles, the retreat marker, and the terrain and crossing modifiers (the per-side modifier is not traced).
- **Map icon states (`mapicons.gui`):**
  - siege progress with breach and garrison icons;
  - attrition indicator;
  - retreat, shattered retreat and exile icons;
  - leader stars;
  - forced-march icon;
  - the combat icon (`combat_mapicon`), with attacker and defender strength, morale bars and modifier strips. **Built 2026-11-28**, without the modifier strips and leader stars. It replaces the two armies' counters while they fight.

  Mercator's unit counter shows only the shield, strength and morale.
- **Outliner (`outliner.gui`):** unit, siege, combat and building entries. Mercator's outliner lists armies and navies by name.
- **Top bar (`topbar.gui`):** treasury, manpower and sailors are now live. Stability, prestige, monarch power, corruption and the others stay C.

## Tooltips

The game builds its tooltips from localisation keys whose names are in the exe, such as `ATTRITION_FROM_SUPPLY_LIMIT`, `SUPPLY_OWNER`, `SUPPLY_CORE`, `TERRAIN_COLON` and `FROM_TECHNOLOGY`. Mercator's tooltips are its own English text. Reading those keys from EU4's localisation files, with the values the tooltips list, would make tooltips match the game word for word: for example, the supply limit tooltip's lines for terrain, owner, core and development.

## Suggested order

1. **The A list:** the Military page, Economy army maintenance and income total, and the province window's supply, manpower, sailors and force limits. These are bindings only.
2. **The siege window:** the data exists, so this is a window.
3. **The combat window** (done) **and the combat map icon.**
4. **Tooltips from EU4's localisation keys.**
5. **The B list**, one formula at a time.
