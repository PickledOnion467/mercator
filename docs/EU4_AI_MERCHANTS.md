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

**Not yet read.** The end of `FUN_1401bd6c0` (the downstream comparison), `FUN_1401be790` (can send), `FUN_1401bd350` (the candidates), and the collect-or-steer decision.

## Status

Partly traced (in this session's worktree), not ported. Mercator places no AI merchants, so the 1445 save's AI trade income (about 125 of 665 countries within 5%) misses their collecting and steering.
