# EU4 AI merchants: trace notes

From eu4.exe, ai_financial.cpp. Addresses are eu4.exe's; fixed-point values are × 1000. These are notes for porting into Mercator; nothing here is ported yet.

## Entry point (`FUN_1401bc1e0`)

**When the country is skipped.**
- AI trade is off (country +0x2440 → +0x79 is 0).
- The country is busy (+0x1764 > 0 with an active entry).
- The country has no provinces and is not a special kind (+0x1344 / +0x26).
- Trade is not unlocked (+0x400 and +0x459 both 0).

**Part 1: re-steer placed merchants.** For each of the country's merchants that is steering (record type 2 in the list from `FUN_1401beaa0`):
- Its node is scored for each outgoing link. The base score is the country's power there (`val`) / max(1, the downstream node's total) + 100.
- The score is then multiplied:
  - × 100 when the country collects in the downstream node;
  - × 10 when it has a merchant there that is not collecting;
  - × 2 when the downstream node's first owner is the country itself;
  - × 1.5 when the country has no power there and the node has only one outgoing link;
  - × 0.5 for a node in a closed trade company region, when the country's navy is at least 10;
  - × 2 when it has its own power there;
  - × 1.33 (0x14a) for an inland / sea mismatch;
  - × 0.1 when another of its merchants already reaches that node.
- The best link is set (command 0x2db9) when it differs from the current direction.
- A steering merchant with no valid link is recalled (command 0x2ac4).

**Part 2: send a new merchant.** When no merchant is travelling (record type 1):
1. `FUN_1401bd350` refreshes the candidate list.
2. For every trade node, `FUN_1401bd6c0` gives a float score.
3. The best node where `FUN_1401be790` allows a merchant gets it. A replacement is considered when the stored best (param +0x14d / +0x14e) is worse.

## Node score (`FUN_1401bd6c0`)

**Value.**
- v = the node's local value (+0xb0) + its incoming value (+0xbc).
- Plus the value of each node upstream of it (the incoming links' sources).
- If both are 0, the node scores 0.

**Total power.** t = max(1, node total power, +200).

**Home node or a node with a merchant already** (+0xad):
- v is multiplied by `TRADE_MERCHANT_PRESENT`: × 2 below 20 months of something (`FUN_140d72920`, value / 1000), × 1 at 20–40, × a constant at 60+.
- In a node of a closed region, the factor is a constant instead.

**A collecting or reachable node.**
- The node scores v × (the country's power / t) when it has power there (`FUN_140b57740` > 0).
- Without a merchant there, that is × (constant − `FUN_140382da0`), a merchant penalty.

**Otherwise (a steering candidate), the node must:**
- be reachable (the per-country node flags at game +0x2230);
- send to a node the country collects in or holds power in.

Its score uses the country's power + `MERCHANT_MAX_POWER_BONUS` against t (with `FUN_1403edb90` for inland nodes), compared with the downstream nodes' values.

**Field reading (settled).** In the 0xc0 country-node entry:
- +0xac is steering (the save's `type=1`);
- +0xad is the home node (`has_capital`);
- +0xae is a merchant present (`has_trader`).

So the "home or merchant present" branch above is the home node. There the value is × `TRADE_MERCHANT_PRESENT` (0.1) × 5 / 2 / 1 / 0.5 for a count from `FUN_140d72920` of below 20 / 40 / 60 / more. The other session reads that count as light ships.

Away from home, a collecting score is × (1.5 − (`TRADE_NON_CAPITAL_OFFICE` + `reduced_trade_penalty_on_non_main_tradenode`)), using modifier 0x25e via `FUN_140382da0`.

**The steering score, in full:**
1. V plus, for each upstream node, the country's power share there × that node's value.
2. × 0.5 when no outgoing link leads to the home node, or × 0.75 when one leads to a collecting merchant.
3. × 1.5 when node +0xb4 is 0. That is probably the node's outgoing value (inferred).
4. × (more than one exit: max(0.2, `TRADE_ADDED_VALUE_MODIFER` + (P + 2) / total); otherwise 0.05).
5. × max(0.5, 1 − (total − P) / (1000 + the AI term at country +0x2440 +0x20)).

**Can send (`FUN_1401be790`).**
- No if the country is already at home there, or has a merchant there.
- No if `FUN_1403532c0` (the node's location) fails.
- Steer when the node is in the +0x2230 table and an outgoing link leads to the home node, to a collecting merchant, or to a reachable single-exit node.
- Otherwise collect, which needs trade power there.

The send is command 0x165, carrying the steer flag.

**Candidates (`FUN_1401bd350`).**
- Merchant records at +0x18: 0 is free, 1 is travelling, 2 is placed.
- Free merchants are listed.
- The placed merchant with the lowest node score is the worst. Merchants whose node feeds another of its merchants' chain are excluded (`FUN_140b5bd90`).

**Decision (the end of `FUN_1401bc1e0`).**
- The best node must score above 0 and pass can send.
- With a free merchant, send it there.
- With none free, move the worst merchant when the best node scores more than 1.5 × its score (`DAT_141dc1718`, a double).
- Recall the worst merchant when its score is negative.
- Nothing happens while a merchant is travelling.

**Cadence.** `FUN_1401b82b0` runs this, then `FUN_1401ba150`, and sets the next evaluation to rand % 15 + 10 days.

**Save check (1445).**
- 1062 merchants: 563 collecting and 499 steering, across 663 countries.
- 547 of them sit in the owner's home node. There a merchant adds `MERCHANT_MAX_POWER_BONUS` (RWA: max_pow 17.32 = 4.32 + 5 + 6 caravan + 2).
- It seems to add `TRADE_MERCHANT_PRESENT` income too (money / total 1.196, against 1.096 without).

## Status

Traced. The port is being written by the other session (`preview_ai_merchants` in eu4_preview_trade.hpp on integration/eu4-interface), with these findings passed on. That includes the home merchant's +2 power and +10%, which `preview_compute_trade` does not give yet.

## Placement against the 1445 save (70 days)

`MERCATOR_PROVINCE_DUMP=ALL` writes `merchant TAG node collect|steer|travel`; scratchpad `cmpmerch.py` compares them with the save's `has_trader` / `type=1` entries. 864 of the save's 1,062 merchants are in the same node with the same role (Mercator places 1,005).
- **Missing in Mercator:** mostly merchants steering from a node out of Mercator's range.
  - South-East Asian minors steer from Canton (Sulu, Maguindanao, Cebu, Patani, Ligor, Samboja; Deli, Jambi, Pahang and Kelantan, which Mercator puts on collecting at home in Malacca).
  - Indian Ocean minors steer from the Ganges delta (Maldives, Ceylon, Gondwana, Jaffna, Kochi).
  - With the default range 200, a debug print shows Canton and the Ganges delta valued highest but `in_range` false.
- **Tried:** measuring the range to any province of the node instead of the node's location. Matches fell to 771 (Mercator 1,151 merchants, many in the Americas and inner Asia), so it was not kept.
- **Open:** EU4's range test (`FUN_1403503d0` and its caller) for these cases. It may measure from coastal provinces through the sea, or to a different point of the node.
- **Also open:** the German minors steering from the North Sea in EU4 but from Saxony or the Rhineland in Mercator (21 and 18 + 14).

**The range test, traced.**
- `FUN_1401be790` (sendable) calls `FUN_1403532c0(country, the node's location province (node +0xa8 +0xdc), 0, 1, 0, 0)`. That checks technology, "trader already there", steering lock, en route, discovery and free envoys, then the range `FUN_1403520d0(country, province, 1000)`.
- **`FUN_1403520d0`.**
  - In range when the country's capital lies in the node.
  - Otherwise it needs the range × 1000 / 1000 ≥ the distance `FUN_1403526b0`.
- **The range, `FUN_1403503d0`:** the technology's trade_range (country +0x2440 +0x54) × (1 + modifier 0x91, `trade_range_modifier`) / 1000 in fixed point. That is Mercator's 200 (dip tech 1 and 2 give 100 each).
- **The distance, `FUN_1403526b0`:** the minimum over the country's owned provinces that have flag `+0x958 & 0x10` and the country in their list at +0x490 (cores?).
  - Each term is min(`FUN_1402d2520`, the straight distance). The straight distance is √(dx² + dy²) × 1000 + 0.5 between the positions at the province table `DAT_14233fed8 +0x6c0`, stride 0x230, +0x7c (packed shorts, x wrapping at the map width).
  - `FUN_1402d2520` is the same straight distance within one landmass (+0x338 / +0x340) and a longer path across them.
  - It is ÷ (1 + `DAT_14233e0bc` (0)) when `FUN_1403f14a0` holds.
  - A second pass does the same over other countries' provinces whose relation entry (country +0x1510, stride 0x48; the entry's +0x128 list → +0x40 → +0x11f) is flagged.
- **Measured** (Mercator positions; node locations are sea zones, e.g. Canton 1371): Deli 382 from Canton, Sulu 261, Maldives and Ceylon 268 / 261 from the Ganges delta. All are over 200, yet EU4 placed merchants there.
- **Tried, not kept:**

  | Change | Matching merchants (of 1,062; 864 before) |
  |---|---|
  | Range ×1.5 | 802 |
  | Range ×2 | 767 |
  | Measuring to any province of the node | 771 |
  | Allies' provinces extending the range | 862 |

- **Open:** what the flagged relations of the second pass are, and whether the position table at +0x7c differs from Mercator's unit positions (for sea zones especially).
- **Checked against `map/positions.txt`** (all seven position pairs, pair by pair): Deli 382–402 from Canton's sea zone 1371, Sulu 261–293, Kelantan 325–344, the Maldives 251–271 and Ceylon 244–271 from the Ganges delta's 1343. All are over 200, so the positions do not explain it either. That leaves the second pass, other countries' provinces through a flagged relation; the save shows no alliance or subject tie that would bring these nodes within 200.

