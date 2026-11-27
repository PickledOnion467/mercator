# EU4 economy calibration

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
