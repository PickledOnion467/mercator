# EU4 economy calibration

- `modifiers.py`: a minimal Clausewitz parser and a per-country modifier sum. It covers national and idea groups, policies, government reforms, estate privileges, country event and static modifiers, the age ability, stability, hired advisors and `base_values`.
- `tax.py`: the tax model, and `survey(save)` to measure it against every country's ledger.
- `manpower.py`: the maximum manpower model.
- `fit.py`: least squares without numpy, for fitting model terms against the ledgers.
- `production.py`: the production model, goods prices from the save's `change_price` section, and `survey(save)`.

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

## Production model, round 1 (1577 save, 124 countries with at least 1 ducat of production)

Monthly production = Σ over controlled owned provinces of goods produced × price × (1 + production_efficiency + local_production_efficiency) × (1 − local_autonomy) / 12.

- Goods produced = base_production × 0.2 × (1 + local trade_goods_size_modifier + global_trade_goods_size_modifier) + flat trade_goods_size.
- **Manufactories inherit the shared `manufactory` building's `trade_goods_size = 1.0`.** They are buildings with a `manufactory = { goods }` list (textile, weapons, wharf and others).
- **Prices:** the save's `change_price` `current_price` already includes its change entries (cloth: 3.0 base, 3.6 with +20%).
- Technology modifiers are now summed per level from `common/technologies/{adm,dip,mil}.txt` (France and Italy at adm 14: +8% production efficiency).
- **Result:** median |error| 27.5%. Real production is a median of 1.37× the model (10th to 90th percentile 1.1 to 1.6×; France 1.33×, Italy 1.58×, Britain 1.52×, Poland 1.85×).
- The spread points to missing country-level production efficiency or goods-size sources:
  - estates and burghers effects (influence and land), triggered modifiers;
  - ruler personalities, government rank, prosperity, trade-company and state edicts;
  - the production leader bonus.

  `production_leader_tag` lists each good's leading producer.

## Round 3: estates (1577 save)

- **Estate loyalty effects** (`common/estates` `country_modifier_happy/neutral/angry`, chosen by `ESTATE_HAPPY_THRESHOLD` 60 and `ESTATE_ANGRY_THRESHOLD` 30) are added for every modifier key, scaled by loyalty / 100. The files say they "scale with loyalty & power". Loyalty scaling fitted best; power (influence) is not yet known.
  - Clergy: +20% tax.
  - Burghers: +20% trade efficiency.
- **The flat national tax was refitted with them, at 10 ducats a year.**

  | | Median tax error | Within 5% | Within 1% |
  |---|---|---|---|
  | Before | 8.5% | 98 | 21 |
  | After | 7.9% | 106 | 32 |

  The large countries now come out slightly high (Britain +3.2%, Italy +3.5%, Poland +4.1%, France +6.0%), which suggests an estate-power factor below 1.
- **Crown land** (`common/estate_crown_land`) only cuts tax below 30% crown land. France's estates hold 6.3% of the land, so it has no effect there.
- **Production is unchanged** (median 27%, about 1.37× short). Its missing sources are not estates. Two production structure variants (autonomy not applied, flat goods scaled) did not narrow the spread.

## Round 4: production structure by least squares (1577 save, 60 countries with at least 3 ducats of production)

Production income × 12 was fitted against per-country sums of three terms, each × price × (1 + production efficiency) × (1 − autonomy):
- base_production × (1 + goods-size modifiers);
- manufactory goods (`trade_goods_size`);
- a per-province constant.

| Terms | Coefficients | Median error | Within 5% |
|---|---|---|---|
| base production only | 0.35 | 20.3% | 9 |
| + manufactory goods | 0.225, 2.15 | 9.6% | 19 |
| + per-province constant | 0.272, 2.176, −0.22 | 8.6% | 20 |

**The base production weight (0.225) is close to EU4's documented 0.2 goods per point. Each manufactory acts like about 2.15 goods, not the 1.0 in `manufactory`'s modifier.** The shortfall in round 1 is therefore mostly manufactories. Candidate causes:
- the +2 production development manufactories add when built (`add_development_from_building`), if `base_production` in the save does not include it;
- goods-size modifiers scaling the manufactory's goods;
- a manufactory-specific multiplier.

Not settled: the fitted 2.15 is a measurement, not yet an EU4 rule. Other production sources found in the files:
- the manufactories institution (+10% goods), not yet spread by 1577;
- some religions (+10% goods), one ruler personality (+10% goods), and province triggered modifiers (10 entries).

Government ranks and country triggered modifiers have no production effects.

## Round 5: manufactories as 2 scaled goods

- **Manufactory development is not in the saved base_production.** French manufactory provinces keep their history value (Hainaut: textile built, base_production 6.0, history 6.0). So the +2 production development from `add_development_from_building` does not explain the gap through base_production.
- **No manufactory-specific rule** turned up in `defines.lua`, `static_modifiers` or `tradegoods`; trade goods have no production effects.
- **Fit variants:**

  | Manufactory term | Coefficients (base production, manufactory) | Median error |
  |---|---|---|
  | goods × goods size × efficiency × (1 − autonomy) | 0.227, **1.998** | 9.2% |
  | without production efficiency | 0.238, 2.719 | 10.9% |
  | without autonomy | 0.225, 1.984 | 9.3% |

- **Rule adopted:** goods = (0.2 × base_production + 2 × manufactory goods) × (1 + goods-size modifiers). This is measured; whether EU4 applies the manufactory modifier twice, or uses a separate rule, is not known.
- **Survey (124 countries):** median error 16.5%, 15 within 5%.

  | Country | Error |
  |---|---|
  | Britain | +0.2% |
  | France | −3.8% |
  | Persia | −4.8% |
  | Bohemia | −11.8% |
  | Japan | −17.4% |
  | Italy | −25.7% |
  | Scandinavia | −31.5% |
  | Poland | −41.7% |

  The base production weight in the fit (0.227 against 0.2) points to about 13% of global goods size still missing on average. The countries far under have country-specific sources not yet modelled.

## Round 6: the 1577 save is modded

`Italy1577_02_11.eu4`'s meta lists three mods:
- **Ages Reformed** (workshop 2896451151): ages, event_modifiers (the `bns_md_*` age-objective modifiers), triggered_modifiers.
- **The Great Exhibition** (2016264376): no `common` files.
- **A CK2 converter mod**, `King_Giuvanni_IX_of_Sardegna_e_Napoli_1263_10_31`. It replaces:
  - history/countries, provinces, diplomacy and wars;
  - common/countries, country_tags, bookmarks and technologies;
  - ages, cultures, custom_ideas, defines, disasters, estates, estate_privileges, event_modifiers, government_reforms, ideas, religions, and triggered and province triggered modifiers.

`modifiers.use_mods([...descriptors])` now layers mods as EU4 does: same-named files override, and `replace_path` drops the folder below. With the three mods loaded, the results barely change:

| | Median tax error | Within 5% |
|---|---|---|
| Tax (flat 10) | 8.0% | 106 of 284 |
| Production | 16.0% | 15 of 124 |

Production: Poland −41.7%, Scandinavia −32.3%, Italy −18.3%, Persia −13.4%, France −3.8%, Britain +4.0%.

**Conclusion: this save is a converted world, not vanilla EU4.** Its remaining gaps (and the fitted constants: the 10-ducat national tax and the 2× manufactory) may come from the converter's rules rather than EU4's. The near-vanilla `England1444_11_13.eu4` (The Great Exhibition only) is two days in, and its ledgers are not monthly figures. **Calibration needs a vanilla save at least a few months past 1444**, played without mods and saved non-ironman.

## Round 7: vanilla ground truth (`France1445_02_02.eu4`)

You made a vanilla, non-Ironman, mod-free text save at 1445.2.2. Your EU4 writes it to `OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games`. Autosaves go to Steam Cloud (`Steam/userdata/<id>/236850/remote/save games`) and are binary. Its ledgers are clean monthly figures: income sums equal `estimated_monthly_income`, and France's tax of 8.702 matches the live Economy tab's 8.69.

**Flat national tax: 12 ducats a year × (1 + global tax modifier), confirmed.**

| Flat tax | Within 0.5% | Within 1% | Within 5% |
|---|---|---|---|
| 11.5 | 77 | 179 | 456 |
| **12** | **122** | 141 | 397 |
| 12.5 | 10 | 15 | 234 |

The 122 countries within 0.5% at 12, and the sharp drop either side, mark 12 as EU4's value. The 1577 save's fit of 10 came from the converter mod's world.

**Estate effects:** with no estate tax effect, median error is 3.25%; scaled by loyalty alone, 4.09%; at full strength, 16.6%.

| Scale | Median error | Within 0.5% |
|---|---|---|
| constant 0.1 | 2.11% | 172 |
| loyalty × territory / 10⁴ | 2.54% | 177 |
| **loyalty / 100 × 0.3** | **2.17%** | **188** |

The files say the effects "scale with loyalty & power". `ESTATE_POWER = 0.3` stands in for estate influence (power), which the save does not store. It should become the computed influence.

**Results on this save:**
- **Tax:** median |error| 1.8%; 235 of 607 within 1%, 449 within 5%. France −1.3%, Venice +1.8%, Castile −5.2%, Ottomans −5.8%, England −8.0%, Austria −22.3% (Austria is likely the HRE emperor's modifiers, not modelled).
- **Production:** median 7.5%; 31 of 71 within 5%. Castile +0.3%, Poland −0.8%, France −4.2%, Ottomans −6.1%, Austria −7.5%, England −9.6%, Venice −10.2%, Muscovy −12.4%. Few manufactories exist at 1445, so the 2-goods manufactory rule (fitted on the modded save) is not confirmed by this save.

## Round 8: estate influence and the HRE (vanilla 1445 save)

**The wiki could not be read.** eu4.paradoxwikis.com returns HTTP 427 to automated fetches and to the app browser, and Claude in Chrome was not available. The rules below come from the game files.

**Estate influence, computed:** base_influence + 100 × granted privileges' `influence` + the save's `influence_modifier` values + land weight × territory, with loyalty/100 × influence/100 scaling.

| Land weight | Median error | Within 0.5% |
|---|---|---|
| 0 | 2.36% | 173 |
| 0.5 | 2.07% | 162 |
| 1 | 1.95% | 157 |

This does not beat the constant `ESTATE_POWER = 0.3` (2.17%, 188 within 0.5%), because the estates' conditional `influence_modifier` blocks, which need trigger evaluation, are missing. The constant stays for now.

**Flat tax income (`global_tax_income`, yearly) now joins the national 12:** (12 + income) × (1 + global tax modifier). It comes from:
- event modifiers;
- the HRE static modifiers. The emperor gets `free_cities_in_hre` (+2 a year per free city) and each free city gets `free_city_in_hre` (+3). A free city is a country whose capital province has `hre=yes` and whose reforms include `free_city`. There are 12 at 1445.2.2, so Austria gets +24 a year.

**Results:** Austria went from −22.3% to +3.2%. Tax now has a median |error| of 1.7%; 243 of 607 countries are within 1% and 459 within 5%.

Large countries still off: Mamluks −12.9%, England −8.0%, Ottomans −5.8%, Castile −5.2%, Jaunpur +10.9%, Vijayanagar +13.7%. These are likely religion, government or triggered modifiers not yet modelled.

## Round 9: manpower and force limits (vanilla 1445 save)

**Maximum manpower (thousands, `max_manpower` in the save)** = (Σ owned provinces' base_manpower × 250 × (1 + local manpower modifiers from buildings and province modifiers) × (1 − autonomy) + global_manpower × 1000) × (1 + global_manpower_modifier) / 1000. `global_manpower` comes from base_values (+10) and other sources.

- **Fit:** median |error| 0.00%; 567 of 665 land-owning countries within 1%, 638 within 5%. France 0.0%, Muscovy −1.0%, Castile +1.2%, Ottomans +1.3%, England +2.0%, Venice +2.9%.
- **The static `land_province` (+25%) and `core` (+75%) local manpower modifiers do not apply** in this form. With them France is +16% and +65%.
- **Austria, the Emperor, needs 44.8k more.** `states_in_hre` (+0.5k each, "each non-free city with capital in HRE") and `free_cities_in_hre` (+1k each) over 102 states and 12 free cities give 63k. Two narrower counts give 44.5k: non-free, non-subject members × 0.5, or members owning their own capital × 0.5 + free cities. One emperor cannot separate them, so this is unresolved.
- **Poland is −25.9%** (6.9k missing), source unknown.

**Force limits** are not in the save. From `static_modifiers`:
- `all_nations`: land_forcelimit +6, naval_forcelimit +12;
- `development`: land_forcelimit +0.1 per development point ("special case, affected by autonomy"), naval_forcelimit +0.1;
- `vassal_subject` and `march_subject`: land_forcelimit +1;
- `states_in_hre` and `free_cities_in_hre`: +0.5 each for the emperor.

France at 1445.2.2: 6 + 0.1 × 246.6 (development × (1 − autonomy)) + 5 vassals = 35.66. The live Military tab at 1445.2.5 showed land 25/35, consistent if EU4 shows the limit rounded down. Checked on France only. Naval force limit (France 14/16) still needs which provinces count (probably coastal ones).
