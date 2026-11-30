# EU4 trade: findings so far (1444 save, 2026-11-29)

Mercator models trade from its home node in `src/extension/eu4_preview_trade.hpp`: no merchants, steering or light ships yet. Notes toward it, checked against `England1444_11_13.eu4`, whose `trade` section records, per node:
- `local_value`, `current` (local plus incoming), `outgoing` and `retention`;
- per country: power from provinces (`province_power`), total power (`val`), `power_fraction`, and the money it takes.

## Node local value

A node's `local_value` is the sum, over its provinces, of goods produced × the good's base price, divided by 12 (monthly). Goods produced are 0.2 × base production.

| Node | Save | Rule |
|---|---|---|
| Champagne | 7.430 | 7.40 |
| Bordeaux | 4.308 | 4.31 |
| Seville | 7.183 | 7.21 |
| Beijing | 4.083 | 4.08 |

Venice (+9%), Lübeck (+20%) and the English Channel run higher. Goods-size or centre-of-trade modifiers are not yet applied.

## Province trade power (exact)

Province trade power = (0.2 × development + centre-of-trade value + the goods' `province_trade_power_value`) × (1 + modifiers) × (1 − 0.5 × local autonomy / 100).
- **Development:** the static modifier gives `province_trade_power_value` 0.2.
- **Centres of trade** (`common/centers_of_trade`): 5, 10 and 25 for levels 1–3.
- **Modifiers:**
  - coastal +25%;
  - mercantilism × 2% (`global_prov_trade_power_modifier` 2.0 at 100 mercantilism; every country starts at 10, which gives +20%);
  - goods (fur, tobacco, dyes +10%, cloves +20%, silk +2 flat);
  - occupied −50%, under siege −25%, blockaded −100%, in a trade company +100%.
- **Autonomy:** `local_autonomy_multiplicative` (−0.5), applied as a separate factor.

With these, France in Champagne comes out 65.053 against the save's 65.051, and Burgundy 36.098, exactly.

## A country's power in a node

The tooltip builder is `FUN_140b57890`. Its terms are:
- `TP_PROVINCE_POWER`: from provinces;
- `TP_SHIP_POWER`: from light ships;
- `TRADE_POWER_CAPITAL`, "Main Trade City in area": +`TRADE_CAPITAL_POWER` 5 in the node holding the trade capital;
- `CARAVAN_POWER` (`FUN_1403edb90`): raw development ÷ `CARAVAN_FACTOR` (3), clamped to `CARAVAN_POWER_MIN` 2 – `CARAVAN_POWER_MAX` 50, × (1 + caravan power modifier), in the capital's node;
- `MERCHANT_MAX_POWER_BONUS`: a merchant present;
- power transferred upstream or downstream.

Capital (5) plus caravan power accounts for every Champagne country with its capital there:

| Country | Gap in save | Capital + caravan |
|---|---|---|
| Liège | 14 | 5 + 27 ÷ 3 = 14 |
| Nevers | 14 | 14 |
| Switzerland | 22 | 22 |
| Geneva | 9.33 | 9.33 |
| Orléans | 21.67 | 21.67 |
| Savoy | 30 | 30 |
| France | 55 | 5 + 50 (capped) = 55 |

Lorraine and Burgundy are about 2.1–2.2 higher than this, and Provence (capital elsewhere) has +6.53; these are not explained yet.

The save's `val` drifts toward `max_pow` over time; that is the save's smoothing, not a rule found here.

## Collection

A collector's `power_fraction` = its power ÷ the node's `collector_power`; France has 126.893 ÷ 417.109 = 0.304. Its `total` = fraction × the node's `current` value: 0.304 × 8.411 = 2.556. Its `money` (2.734) is `total` × about 1.07, which is likely trade efficiency.

## Value flow between nodes

These rules are checked on the save's own node values:
- **Total and retained value:** a node's total value is local + incoming. It keeps (`current`) total × retention and sends total × (1 − retention) on.
  - Bordeaux: 4.308 × 0.492 = 2.12 kept and 2.188 sent.
  - Champagne: (7.43 + 2.953) × 0.19 = 1.972 sent.
- **Retention:** `retain_power` ÷ (`retain_power` + `pull_power`); Champagne gives 417.109 ÷ (417.109 + 98.315) = 0.809.
  - `retain_power` is the collectors' power.
  - `pull_power` is the power of non-collecting countries whose home node (trade port) lies downstream. In Champagne that is every non-collector except Provence (home Bordeaux) and Aragon (home Valencia): 115.642 − 17.327 = 98.315.
- **Splitting:** what is sent splits over the outgoing links by `steer_power`, which is 0.5 / 0.5 for Champagne with no merchants steering. Each downstream node's incoming is the sum of its upstream nodes' `value_added_outgoing` × that share; the English Channel matches exactly (3.958).
- **Added value:** `value_added_outgoing` equals `outgoing` at the start. `TRADE_ADDED_VALUE_MODIFER` (5%) applies when merchants steer.

## Trade income

**Income in a node (`FUN_140b58e90`):** power share × the node's value × (1 + trade efficiency + `TRADE_MERCHANT_PRESENT` 0.1 when the country has a merchant there or the node is its home).

**Trade efficiency (`FUN_140333070`):** the technology value plus the country's `trade_efficiency` modifier.
- Technology: diplomatic technology 3 gives 0.02.
- In the save, money ÷ total is 1.0698 for France, Burgundy, Castile and the Ottomans: 0.02 from technology plus 0.05.
- The 0.05 matches the Burghers estate's `country_modifier_neutral` (`trade_efficiency` 0.2), which scales with the estate's influence: 0.2 × about 25%.
- Countries without Burghers (natives, tribes) come out near 1.005; England and Geneva at 1.12, and Venice at 1.22.
- Estate influence is therefore an input to trade income, and Mercator does not model it yet.

**Estate influence (`common/estates/*`, defines).**
- **Influence:** `base_influence` (Burghers 10), plus each `influence_modifier` whose trigger holds (Burghers: +5 with a centre of trade, +5 with a province of 30+ development, −5 when trade is under 25% of income …), plus `ESTATE_INFLUENCE_PER_DEV` (0.5) per percent of land the estate holds, plus privileges.
- **France's Burghers:** 10 + 5 (centre of trade) + 0.5 × 17.0 (its land in the save) = 23.5, which gives 0.2 × 23.5% = 0.047 against the 0.05 in the save. The remainder is open.
- **Still needed:**
  - the land each estate holds at the start, which the game distributes at startup (`ESTATE_MIN_DISTRIBUTED_CROWNLAND` 30, `ESTATE_START_CROWNLAND_INFLUENCE` 10);
  - how the `country_modifier_*` scale "with loyalty and power".

**Estate land at the start.** At game start (`FUN_1402e64f0`, `GenerateNonHistoricalAttributes`), crown land below `ESTATE_MIN_DISTRIBUTED_CROWNLAND` (30) is raised to 30. The estates' own shares are dealt out elsewhere (`FUN_14040da10` or `FUN_14037c730`, not traced yet). France in the save: Church 17.0%, Nobles 31.0%, Burghers 17.0%, crown 35%.

**Estate land shares (`FUN_14040da10` DistributeDevelopmentToEstates → `FUN_14040e450`).**
- **Share:** an estate's share of distributed development = its influence (clamped to 0–100%) ÷ (the crown weight + every estate's influence).
- **Crown weight:** `ESTATE_START_CROWNLAND_INFLUENCE` 0.10 at the start of a new game, or `ESTATE_CROWNLAND_INFLUENCE` 0.60 plus absolutism later.
- **New development:** shares blend with existing land, (share × new + old share × old) ÷ total.
- **Minimum crown land:** raised to 30% afterwards (`GenerateNonHistoricalAttributes`); the estates' 70% keeps their influence ratio.
- **France in the save:** Church : Nobles : Burghers = 17.0 : 31.0 : 17.0 (1 : 1.82 : 1), consistent with Burgher influence 15 (10 base + 5 for a centre of trade). Crown land is 35% after the 1444.11.12 land seizure.
- **Still needed:** each estate's influence triggers evaluated at the start date.

**Mercator (2026-11-29).** The import now computes each estate's start-date influence and land (`estate_influence`, `estate_land`, `crown_land`).
- **Influence conditions:** the evaluator decides `capital = N`, `any_owned_province` (development and centre-of-trade level), ruler skills, and the start-date constants (no estate disaster, no global flags, no trade income yet, stability 0, the year 1444).
- **Still missing:**
  - privileges granted in history: France's Nobles have `estate_nobles_french_strong_duchies` (+10 influence, granted 1444.10.1);
  - conditions such as `dominant_religion`, `is_part_of_hre`, `has_ruler_modifier` and other estates' influence. No country decides all its conditions yet, so `estate_influence_known` is false everywhere.
- **France:** Church 10, Nobles 10 + 10 (privilege), Burghers 10 + 5 (centre of trade) − 5 (low trade income) give land 1 : 2 : 1 before the 1444.11.12 land seizure, against 1 : 1.82 : 1 in the save. The seizure's rule is not traced.

**Influence conditions decided (2026-11-29).** The start evaluator now also decides these conditions:
- `janissary_percentage`, `num_of_janissaries` and `num_of_qizilbash`: false above 0, since the 1444 save has no such regiments;
- `dominant_religion`: the religion with the most owned development, and `= ROOT` for the state religion;
- `is_part_of_hre`: the capital's history `hre = yes`;
- `has_ruler_modifier`: the history's `add_ruler_modifier` since the last `monarch`;
- `owns = N`.

**Coverage:** 520 of the 665 living countries now decide every estate influence condition, against 0 before. What is still undecided (`MERCATOR_UNDECIDED_LOG=<file>` lists it) belongs to countries that do not exist in 1444.

**Land against the save is still poor:** of 1,267 estates, 13 are within 0.6 points, and the median error is 4.5. Two causes are visible:
- **Estate sets differ:** Kano has Dhimmi in the save, while Mercator gives it Clergy.
- **Government-specific influence is missing:** free cities such as Rothenburg, Ravensburg and Ulm have Burghers at 3 × the other estates (39.06 against 12.97 each), where Mercator gives them half.

Identical save values across countries of the same kind show that start land depends on influence alone.

**Country influence modifiers (2026-11-29).** `<estate>_influence_modifier` and `all_estate_influence_modifier` from reforms, base values and national traditions add 100 × their value to influence; free_city's `burghers_influence_modifier` 0.1 is +10.

**Comparison method:** the save is two days into the game, and the AI has already seized land, raising crown land to 35% in 408 countries (`ESTATE_MIN_WANTED_CROWNLAND` 33). So the check compares each estate's share of the estates' land, which the seizure leaves alone.

**Results against the save,** for the 367 countries whose estate set matches (1,077 estates):
- shares within 1.5 points: 685, against 299 before;
- median error: 0.03 points, against 6.7.

The largest remaining errors are the countries with history land changes (Denmark, Granada, Zimbabwe, Tunis, France). 162 countries still have a different estate set.

**DLCs and the comparison save (2026-11-29).** Mercator follows the DLCs enabled in the player's last EU4 run (`game.log`). There, The Cossacks, King of Kings, Dharma, Res Publica and Leviathan are disabled, so countries get no Dhimmi or Indian estates, as EU4 would give them.

`England1444_11_13.eu4` was made with nearly every DLC. `MERCATOR_DLCS=<save>/meta` makes a study run use the save's `dlc_enabled` list. With it:
- estate-set mismatches fall from 162 countries to 23;
- estate shares within 1.5 points: 732 of 1,158.

DLC-conditional reform attributes now need every `has_dlc` in their `allow` and none of the `NOT = { has_dlc }`. Before, only the last `has_dlc` was read.

**Remaining estate-set mismatches:**
- Correction (2026-11-30): the comparison script missed save estates written without a `loyalty` line. Augsburg, Bamberg, Liège and the other prince-bishoprics do have Nobles in the save (Augsburg: 23.3% of land). With the script fixed, estate types differ for only 3 countries: Ming (Eunuchs), the Ottomans (Janissaries) and SHY.
- Cossacks were missing for Lithuania, Muscovy and three others; fixed. Two parts:
  - `unit_type` is now a country fact: the history's value, or else the technology group's name, which holds for every country in the save;
  - `any_owned_province = { has_terrain = X }` is now read.

  Self-referencing `has_estate` tests count as absent once nothing else changes, since no estate is held before the start. 18 countries now differ.
- Janissaries are missing for the Ottomans, and Eunuchs for Ming.

**Start conditions decided (2026-11-30).** `any_owned_province` with religion and culture tests (and ROOT), `accepted_culture`, `num_of_cities` and scripted triggers are now decided at the start. No start condition stays undecided for an existing country. Against the save, with its DLCs and the fixed scripts:
- land-holding estate sets match for 437 of 535 countries, against 419 before;
- estate shares within 1.5 points: 787 of 1,283 compared estates, against 764 of 1,220.

**History land changes (2026-11-29, not applied).** 28 country histories carry undated `change_estate_land_share` blocks; France has Nobles +10, Church −5, Burghers −5. Applied after Mercator's start distribution, they make France worse: 12.5 / 45 / 12.5 against the save's 17.0 / 31.0 / 17.0, where the distribution alone gives 17.5 / 35 / 17.5. So the game must apply them before `DistributeDevelopmentToEstates`, which then blends or overrides them. Other cases from the save, all three estates in %:
- Castile, Nobles +10 and Church −10: 12.4 / 41.8 / 10.8;
- Denmark, Church −15: Church 0.5;
- Riga, Burghers +20: Burghers 40.

For 20 of the 28 countries, Mercator cannot yet decide all the influence conditions, so it falls back to equal shares and these cases cannot be checked. Both are open.

**Mercator's trade (2026-11-29).** `preview_compute_trade` runs these rules over the trade network: every country collects in its capital's node.
- **Check against the 1444 save** (home-node income, where the save's AI has merchants placed):
  - France 2.685 against 2.734; Burgundy 2.032 against 2.024; Liège and Nevers within 5%;
  - median error over 658 countries 16%.
- **Total trade income:** about half the save's, because the AI places merchants at the start. England and Venice are high in the save because their merchants steer trade home.
- **Treasury:** trade is added monthly, and the Economy page shows it.

Side finding: diplomatic technology 3 also lists `naval_maintenance` +0.1. The traced fleet upkeep (`FUN_1403c6010`) uses `NAVAL_TECH_MAINTENANCE_IMPACT` 0.02 x the technology level instead, which matches the save within 1% for France and England; it is not a separate term.

## Still to work out

- Incoming value: how upstream nodes pass value down (`TRADE_PROPAGATE_DIVIDER` 5, `TRADE_PROPAGATE_THRESHOLD` 2, `TRADE_ADDED_VALUE_MODIFER` 0.05).
- Retention against steering.
- The home-node bonus: France's `val` of 126.9 against 65.1 from provinces.
- Merchants.
- Trade efficiency.
- Each country's `money` per node: France takes 2.734 in Champagne, and its total trade income is 5.468 a month.
