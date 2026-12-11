# Day-zero formula check

The older exactness check (`tools/eu4_parity/exact_check.sh`) plays Mercator forward from 1444.11.11 to a save's date
and compares. Its misses mix two things: formula errors, and the game having moved differently (dice, AI choices,
events). The day-zero check separates them: it lays the save's own inputs over Mercator's state, recomputes the derived
values without advancing time, and compares only what a formula computes.

## Running it

```
OUT=D:/mercator_runs/exact bash tools/eu4_parity/day0_check.sh d45 France1445_02_02.eu4 rolls_France1445_02_02_norec.txt
DLCS=meta1444.txt OUT=... bash tools/eu4_parity/day0_check.sh d44 England1444_11_13.eu4 rolls_opt1444.txt
```

1. `save_state.py` writes the save's inputs to a plain state file. It writes inputs only, never a derived value.
2. Mercator runs with `MERCATOR_IMPORT_STATE=<state file>` and no clock days. `eu4_preview_save_state.hpp` imports the
   state, reapplies the static modifiers scaled by it and recomputes the economy, then `MERCATOR_EXACT_DUMP` writes the
   values. stderr's `MERCATOR_IMPORT_STATE:` line counts what was imported and everything that was not.
3. `day0_report.py` compares by subsystem; `production_check.py` splits production; `trade_check.py` checks trade power.

## Classes of value

| class | meaning | a miss means |
|---|---|---|
| derived | a formula's result: incomes, expenses, maximum manpower and sailors, unrest, average autonomy, navy strength | a formula error, or an input not imported yet |
| imported | read from the save | the import is incomplete (all are 100% now) |
| not imported | state that is neither: alliances, subjects, splendor | a missing input, not formula accuracy |

There is deliberately no total over all classes: a single percentage hides which subsystem is wrong.

## Tolerance and rounding

EU4 holds fixed point and writes 3 decimals. A value is exact when Mercator's, rounded to 3 decimals, is within 0.0015
of the save's (one unit in the last place, for a value Mercator holds in floating point). "within 1%" is reported beside.

## Inputs imported

- Provinces: owner, controller (only to a country that already holds land), base development, local autonomy.
- Countries: stability, prestige, legitimacy, mercantilism, army and navy tradition, corruption, war exhaustion,
  treasury, manpower, sailors; the land, naval and root-out budget sliders.
- Country modifiers (events, decisions): the list becomes the save's, with the days left.
- Advisors: the seats become the save's (type, skill, culture, religion, date).
- Estates: privileges (granted or revoked with their effects), each estate's land and loyalty, crown land.
- Government reforms (when the government type matches; a different type is reported).
- Diplomacy: alliances, royal marriages, guarantees, trade power transfers.
- Trade power per node (save `val`): only what reads it downstream (the merchant republics' goods bonus) uses it, so
  production is checked apart from trade power. The trade dump recomputes trade power from the inputs.

Not imported yet (reported): technology levels that differ, province modifiers, buildings, armies and fleets, merchants,
rulers and heirs, subjects, missionaries, mothballed forts.

## Results, 1445.2.2 save (day zero, after each input was added)

| subsystem | value | 83-day run | day 0, first | + sliders | + modifiers, advisors | + estates | + diplomacy, reforms |
|---|---|---|---|---|---|---|---|
| taxation | income_0 | 78.3% | 55.0% | 55.0% | 56.4% | 69.0% | 69.5% |
| production | income_1 | 55.5% | 51.6% | 51.6% | 51.7% | 51.7% | 58.9% |
| trade income | income_2 | 11.6% | 8.9% | 8.9% | 8.9% | 9.0% | 9.0% |
| gold | income_3 | 98.9% | 98.8% | 98.8% | 98.8% | 98.8% | 98.8% |
| manpower | max_manpower | 73.4% | 69.2% | 69.2% | 69.3% | 69.3% | 69.3% |
| sailors | max_sailors | 88.4% | 85.4% | 85.4% | 85.6% | 85.6% | 85.6% |
| unrest | average_unrest | 53.8% | 42.4% | 42.4% | 45.1% | 46.2% | 46.2% |
| autonomy | average_autonomy | 95.9% | 98.0% | 98.0% | 98.0% | 98.0% | 98.0% |
| army maintenance | expense_6 | 71.1% | 1.4% | 71.7% | 72.6% | 75.6% | 75.6% |
| navy maintenance | expense_7 | 96.5% | 59.2% | 97.6% | 97.6% | 97.6% | 97.6% |
| fort maintenance | expense_8 | 98.5% | 88.6% | 88.6% | 88.6% | 88.6% | 88.6% |
| advisors | expense_0 | 97.4% | 89.6% | 89.6% | 89.6% (97.6% within 1%) | 89.6% | 89.6% |
| root out corruption | expense_27 | 98.5% | 96.5% | 99.5% | 99.5% | 99.5% | 99.5% |

Findings so far:
- The save's `average_autonomy` counts the capital at CAPITAL_MAX_AUTONOMY (0): Bremen's one province holds 49.7 and
  averages 0. The dump averaged raw autonomy; fixed (83-day check 79.1% -> 95.9%).
- The save's `produced_goods_value` is an amount of goods, not a value (ABB's grain 0.38 = 0.95 / price 2.5).
- England's and Portugal's army and navy maintenance are exactly twice the save's with the save's slider at 1.0: the
  expense table is last month's, and their slider was lower when it was booked. A timing difference, not a formula.
- Production depends on government reforms through the merchant republics' goods bonus (plutocratic monarchies count),
  and the AI takes many reforms in the first days: importing them took production from 51.9% to 58.9%. Countries
  transferring trade power (Majapahit, Sindhudurg, Madurai, Bulungan) get the trade league member factor.
- Production now: 392 exact, 156 differ in goods amounts in the same provinces, 111 differ only after the goods. For those
  the implied efficiency is 0.3-1.7 points off Mercator's (0.02 or 0) with no single factor; prices are at base in the
  save. Open; `production_check.py --show TAG` prints each province's goods x price x (1 + efficiency) x keep.
- Unrest: 63 countries are exactly 2 off (both signs: Ragusa, Saluzzo +2; Athens, Connacht -2), and the 83-day replay
  gets them right (Ragusa -6 as saved; -4 at day zero). So an input the first 83 days set is still not imported; it is
  not ruler personalities (they match the rolls) nor stability (imported). 75 more are off by under 0.005 (fixed point).
- Maximum manpower: the misses are mostly within 0.4% (ratio 1.000-1.004), i.e. rounding in the sum, plus a few 2% and
  11% steps. Not traced yet.
