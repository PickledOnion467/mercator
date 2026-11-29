# EU4 trade: findings so far (1444 save, 2026-11-29)

Trade is not modelled in Mercator yet. Notes toward it, checked against `England1444_11_13.eu4`, whose `trade` section records, per node:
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

## Province trade power

Countries in Champagne without a centre of trade have power 0.24 × development: Liège 15 → 3.6, Geneva 13 → 3.12. A level-1 centre of trade adds 6 (Switzerland, Lorraine), so the form looks like 1.2 × (0.2 × development + centre of trade).

Centre-of-trade values: level 1 = 5, level 2 = 10. France's three level-2 centres give 30.

The ×1.2 and the effect of autonomy are not settled:
- France is 65.051, against 65.13 with development scaled by (1 − autonomy);
- Burgundy is 36.098, against 35.48 with (1 − autonomy) and 36.1 with (1 − autonomy / 2).

The trade-power function in `eu4.exe` should be traced next; trace it from the `province_trade_power` modifiers and the `TRADE_*` defines.

## Still to work out

- Incoming value: how upstream nodes pass value down.
- Retention against steering.
- The home-node bonus: France's `val` of 126.9 against 65.1 from provinces.
- Merchants.
- Trade efficiency.
- Each country's `money` per node: France takes 2.734 in Champagne, and its total trade income is 5.468 a month.
