# EU4 economy calibration

- `modifiers.py`: a minimal Clausewitz parser and a per-country modifier sum. It covers national and idea groups, policies, government reforms, estate privileges, country event and static modifiers, the age ability, stability, hired advisors and `base_values`.
- `tax.py`: the tax model, and `survey(save)` to measure it against every country's ledger.

Python helpers for working out EU4's income, manpower and force-limit formulas against real EU4 saves, before porting the rules to Mercator.

- `eu4save.py`: reads province blocks (`-<id>={...}`) from an uncompressed text gamestate, with a few field helpers.
- `calib.py`: loads a gamestate's provinces and countries, reads each country's `ledger` income table, and reads building modifiers from the installed `common/buildings`.

Extract a save first. Non-ironman `.eu4` files are zips holding a text `gamestate`:

```
python -I -c "import zipfile,sys; open('gamestate','wb').write(zipfile.ZipFile(sys.argv[1]).read('gamestate'))" "<save>.eu4"
```

## Findings so far (2026-11-27)

- **The ledger at the start is not a monthly figure.** In `England1444_11_13.eu4` (two days in), the `ledger` income tables run about twice a month for large countries and up to 28× for small ones. Use a mid-game save. In `Italy1577_02_11.eu4` the ledger sums exactly to `estimated_monthly_income` (Italy: tax 63.0, production 49.8, trade 107.6; total 221.6).
- **The ledger's income order** is tax, production, trade, gold, tariffs, vassals, and then the rest of the Economy tab.
- **Tax, 1577 save, 291 countries:**
  - The ratio of monthly tax to Σ base_tax × (1 − local_autonomy/100) / 12 has a median of 2.90.
  - Adding buildings' `local_tax_modifier` (temple 0.4, cathedral 0.6) brings the median to 2.29 (France 1.19, Poland 1.33, Italy 1.72).
  - The remaining spread is country modifiers: ideas, policies, estates, government and reforms, advisors, ruler, stability, events and age abilities. Native one-province nations earn about 1.7-2.1 a month from 1 base tax, which is a separate native or tribal income mechanic.
- `local_autonomy` is written only when it is non-zero.

## Tax model, round 2 (1577 save, 284 countries with at least 1 ducat of tax)

Monthly tax = (Σ over controlled owned provinces of base_tax × (1 + local_tax_modifier + global_tax_modifier) × (1 − local_autonomy) + 12 × (1 + global_tax_modifier)) / 12.

- **Occupied provinces pay the owner nothing.** France, at war with 20 occupied provinces: −1.1% this way, +19% with the `occupied` static modifier's −50%.
- **A flat 12 ducats a year of national tax** reduced the median error from 51% to 9.6%. It is not found in the data files yet; it was found by fitting.
- **Local modifiers:** buildings and province event modifiers.
- **Global modifiers:** the sources listed in `modifiers.py`, including the treasurer's +10%.
- **Result:**
  - Median |error| 8.5%: 21 countries within 1%, 40 within 2%, 98 within 5%, 160 within 10%.
  - Every country above 15 ducats a month is within −10% to +16%; most are within ±6% (France −1.1%, Britain −1.0%, Italy −1.6%, Bohemia −6.1%, Japan +6.7%).
- **Not modelled yet:**
  - ruler and consort personalities;
  - government rank;
  - `common/triggered_modifiers`, which need trigger evaluation;
  - corruption, estate land and influence effects;
  - religion and church aspects, the papacy, the HRE;
  - native and tribal income (natives are still about −40%);
  - colonial nations (Cxx) and custom nations (Zxx).
