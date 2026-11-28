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

`FUN_1409facf0` returns the province's value of modifier slot 0x52, passed through an optional game-rule hook, plus `SUPPLYLIMIT_BASE_MULTIPLIER` (6). The 6 is added at the end. Where slot 0x52 is built (terrain, development and the percentage modifiers) is not traced yet. Mercator keeps its fitted formula, which matches seven live tooltips within 1.

## Still to trace

- Where supply-limit slot 0x52 is built, and the attrition formula.
- The per-side combat modifier (`param_1 + 0x18`, which probably includes terrain and crossing).
- The flank branch.
- Naval combat.
- The starting treasury.
- The AI.
