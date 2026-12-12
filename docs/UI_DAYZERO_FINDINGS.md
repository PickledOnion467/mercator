# Day-zero UI comparison: findings

Reference: EU4 started directly (`tools/eu4_ui/ui_session.ps1 -Target eu4 -Tag FRA`), France, paused 11 November 1444,
3440x1440 borderless, UI scale 1.0, English, no mods, all installed DLC. Mercator: `ui_session.ps1 -Target mercator
-Tag FRA` (MERCATOR_START_TAG), same size after F11. Captures are in `D:\eu4_ui_runs\ref3440` (EU4) and
`D:\eu4_ui_runs\merc3440` (Mercator); `compare_state_window.png` puts the state screens side by side.

Inputs that differ: EU4's camera position and zoom were not reproduced exactly (both centre on France; screens compared
are anchored windows, so the map behind them does not matter). EU4's state screen shows Nemours, Mercator's Paris: both are
in the Île-de-France area, so the state screen is the same.

## Province window, state tab (EU4 state_window), Île-de-France

`compare_state_window.png` is the first comparison; `compare_state_window_2.png` (Mercator `merc3440/34_state.png`) is
after the fixes below.

| Item | EU4 | Mercator before | Now | Kind |
| --- | --- | --- | --- | --- |
| Tab click | opens the state screen | did nothing (fixed in dd0abf1) | opens it | binding |
| Title | Capital State of Île-de-France | Territory of | Capital State of: the start's states are registered when the player takes a country (EU4 has them from its setup); the simulation is unchanged | simulation timing |
| State income | 2.44 | 2.60 | 2.44 (a state pays state maintenance) | follows from the title |
| Governing capacity | 0.54 | 13.50 | 0.54 | follows from the title |
| Edict box, prosperity gauge, header buttons | present | missing | edict box, gauge and strip with Mandate of Heaven on a state; concentrate development and centralize state with Leviathan; core all always; make/abandon state shown for everyone, enabled for the player | layout |
| Trade company investments | not shown | shown | EU4's predicate (FUN_140ad71b0): Dharma and a province of the player's trade company in the area, not region membership | condition |
| Row order | Chartres, Nemours, Paris, Valois | Valois, Paris, Nemours, Chartres | as EU4 (sorted by the player's core, insertion sort reverses area order) | formatting |
| Owner scroll on Valois (owned by Orléans) | none | shown | none: the scroll is a core of the player | binding |
| Unrest column | -8%, -8%, -11%, -7% (green) | -8.0 ... (white) | -8%, -8%, -8%, -7%, in vic_18's own green | formatting; Paris's extra -3 is open (below) |
| Fort column | 0 printed | blank for 0 | 0 printed | formatting |
| Devastation column | 0% (yellow) | blank | 0% (yellow) | binding |
| Name and Culture headers | centred text | missing | centred (a button's text is centred unless it has a format) | layout |

Still different:
- Paris unrest: EU4 -11%, Mercator -8%. Static modifier `friendly_regiments` (local_unrest -1 per friendly regiment) is
  not simulated; France's army in Paris would explain the -3. A simulation item.
- EU4's income label shows the owner's flag inline (STATE_INCOME_LABEL "State Income (@$OWNER$):") and a ducat icon after
  the value; Mercator's text renderer has no inline icons, so it prints the country name.
- EU4's title colours the area name (§Y); Mercator colours only whole values.

## Province window, province tab (Paris)

EU4 reference `ref3440/03_province_window.png`, Mercator `merc3440/03_province_window.png`: unrest EU4 0.0 vs Mercator
-8.0, manpower 2,100 vs 1,750, trade power 17.5 and value 5.65 vs blank, autonomy 0.0% vs blank, institution and
local values blank in Mercator. Tax 0.69 vs 0.70, production 0.48 equal.

## Top bar

EU4: 66 ducats, 11,798 manpower, 335 sailors. Mercator: 50 ducats, 29,338 manpower, 2,819 sailors. The treasury tooltip in
Mercator says the value is approximate and lists unmodelled items; EU4's lists last month's income and expenses.

## Country window

Mercator opens on Government, EU4 on Court. The tab row sits about 20 px lower in Mercator (y 216 vs 194 at 3440x1440).
Court: EU4 shows ruler, heir and consort with stats and ages and three advisor slots with costs; Mercator's court page
is mostly empty.

## Input

- EU4's province window tabs need the button held (a 60 ms SendInput press did nothing; a press held for one second worked).
  Its other buttons accepted 60 ms clicks.
- Mercator: a click two seconds after switching to fullscreen fell through to the map (`covered=0` in MERCATOR_UI_TRACE)
  and selected the sea zone under the window; three further tries three seconds after opening the window were claimed.
  The interface's hit areas follow its last paint, so a press before the next paint can reach the map.
