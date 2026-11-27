# Interface parity audit

`tools/ui_parity_audit.py EU4_ROOT [--json out.json] [--apply names.txt]` compares Mercator's campaign layout
(`assets/eu4-preview/campaign.gui`) element by element with the installed EU4 interface file each menu reproduces.

## Method

- **Parsing.** Both files are parsed into element trees. Absolute positions sum the positions down the tree. Sliding
  windows are measured at their `show_position`, where the player sees them, and an `orientation` anchors an element
  to its parent's corner or centre using the parent's size.
- **Offset.** Each Mercator window's offset from EU4 is the median displacement of elements whose sprite is unique on
  both sides. Every country page measures the same offset, (+15, +20); the country window's tabs are held to it.
- **Matching.** Sprite-bearing elements match by sprite name, nearest after the offset. Text boxes match best score
  first: a shared name token outweighs 15 px of distance, and without one only a box within 12 px in the same font
  matches.
- **What is compared.** Position (over 1 px), width (`size` against EU4's `maxWidth`), alignment (`format`) and font.
  The audit also lists EU4 elements with no Mercator counterpart, and the reverse.
- **Applying fixes.** `--apply` writes EU4's position, width, alignment and font onto an allowlist of Mercator
  elements. Each pair is reviewed first, so an unrelated pairing is never applied.

## Fixed in this pass

| Menu | Corrections (to the installed file's values) |
| --- | --- |
| Country window | All 14 tabs: 7 px too high, and drifting −3 to +20 px across the row. |
| Government | Absolutism values (42 px), government name (200 px), culture (350 px), the "Accepted Cultures" label (x 57, 180 px). |
| Diplomacy | Opinion, reputation and improve-relations icons and values (EU4's positions; the last 64 px, right-aligned); rank label 2 px higher; heir 200 px wide; label widths; "Heir" without a colon; the empty enemies and rivals boxes EU4 shows. |
| Ideas | Title (212 px) and tradition and ambition values (60 px). |
| Religion | Unity (40 px, centred) and missionary strength (centred). |
| Court | Consort (400 px). |
| Trade | The three "none" texts (2 px lower, `vic_18_grey`, EU4's "None", since there are no embargoes or transfers at the start); embargo label (160 px); merchants value (96 px). |
| Stability | The value (22 px) and ten labels and values at EU4's widths. |
| Decisions | Administrative, diplomatic and military capacity (2 px for one; 30 px, centred, `vic_22`). |
| Estates | Crown land (130 px) and agenda (100 px) titles. |
| Top bar | All eleven values at EU4's positions, widths and alignment (right; monarch points left); merchants, diplomats and missionaries in `ToolTip_Font`, 2 px lower; age title (160 px); player country (340 px). |
| Ledger | Page number (x 763, 135 px). |

Fonts are now resolved through EU4's `bitmapfont` definitions in `interface/core.gfx`. `ToolTip_Font` is
`gfx/fonts/garamond_16`; before, any alias without its own `.fnt` file fell back silently.

The top bar was checked against the live EU4 frame at 1× interface scale: frame, slots and right-aligned values
coincide.

## Coverage

| Mercator window | EU4 file | Mercator elements matched | EU4 elements | Remaining differences | EU4 elements without a Mercator counterpart |
| --- | --- | ---: | ---: | ---: | ---: |
| `country_window` | `countryview.gui` | 14 / 35 | 15 | 0 | 1 |
| `country_government` | `countrygovernmentview.gui` | 13 / 20 | 67 | 2 | 54 |
| `country_diplomacy` | `countrydiplomacyview.gui` | 53 / 63 | 143 | 0 | 90 |
| `country_economy` | `countryeconomyview.gui` | 27 / 94 | 38 | 0 | 11 |
| `country_military` | `countrymilitaryview.gui` | 100 / 102 | 118 | 4 | 18 |
| `country_technology` | `countrytechnologyview.gui` | 4 / 78 | 27 | 3 | 23 |
| `country_ideas` | `countryideasview.gui` | 5 / 20 | 26 | 0 | 21 |
| `country_religion` | `countryreligionview.gui` | 17 / 18 | 196 | 3 | 179 |
| `country_missions` | `countrymissionsview.gui` | 0 / 2 | 38 | 0 | 38 |
| `country_court` | `countrycourtview.gui` | 21 / 24 | 56 | 0 | 35 |
| `country_subjects` | `countrysubjectsview.gui` | 4 / 9 | 96 | 2 | 92 |
| `country_trade` | `countrytradeview.gui` | 30 / 36 | 72 | 0 | 42 |
| `country_stability` | `countrystabilityview.gui` | 26 / 29 | 81 | 4 | 55 |
| `country_decisions` | `countrydecisionsview.gui` | 11 / 13 | 39 | 3 | 28 |
| `country_estates` | `countryestatesview.gui` | 5 / 8 | 23 | 3 | 18 |
| `province_window` | `provinceview.gui` | 99 / 165 | 330 | 116 | 231 |
| `realm_hud` | `topbar.gui` | 39 / 43 | 64 | 0 | 25 |
| `ledger` | `ledger.gui` | 12 / 23 | 28 | 0 | 16 |
| `outliner` | `outliner.gui` | 2 / 57 | 3 | 0 | 1 |

How to read the table:

- **Remaining differences.** Outside the province window, these are pairings reviewed and rejected: Mercator's own
  explanatory texts placed near unrelated EU4 fields, for example the decisions heading against EU4's policies label.
  They are not errors to apply.
- **Province window.** It was matched pixel for pixel against a live EU4 capture of London at 3440×1440
  (`PROVINCE_INTERFACE_COMPATIBILITY.md`). Its systematic 3–4 px and 57–90 px departures from `provinceview.gui` are
  left as they are, because at that resolution the engine places elements where the live capture shows them, not
  where the file alone says. Where a live capture exists, it outranks the file.
- **EU4 elements without a counterpart.** These include every conditional variant (each religion's mechanic, each
  government's interactions) and every simulation-driven control, so they overstate the gap. Even so, they show where
  menus are not yet at parity.

The economy and military counts above include their row and slider elements, which the audit lists as extra because
EU4 keeps them in separate row windows. The military's four remaining differences are elements EU4 places in code,
positioned from the live capture (below), not from the file.

## Rebuilt from EU4's windows

`tools/gen_eu4_page.py` writes a country page from the EU4 window it reproduces. Each element keeps EU4's position
(+7, +10 into the page), sprite, font, alignment and width, and `scale` becomes an explicit size. Text keys are
localized from the installed English files. Values the engine computes show "-" with a tooltip, unless a start-date
fact is bound. Buttons are drawn but disabled.

- **Economy** (`countryeconomyview`). The 11 income rows and 10 expense rows, in EU4's order, use EU4's row template
  (`countryeconomyview_listitem`, 17 px) and slider template. They were read from a live capture of EU4 1.37.5, since
  the engine fills these lists in code. New games start with every maintenance slider full and corruption spending at
  nothing. Development is bound (252 for France, the same as EU4).
- **Military** (`countrymilitaryview`). It has:
  - the unit table with EU4's unit-type strip frames, and the land header from the technology group ("Western Unit
    Tech");
  - the leader list on EU4's `leader_list_entry`, showing each leader's type icon and fire, shock, maneuver and siege
    pips from history;
  - the forts count as active over total.

  The fort buttons, forts icon, maintenance checkbox and recruit row are placed in code. They were measured from the
  live capture: each sprite's visible centre minus half its texture. The background follows EU4's `if_resolution`:
  590, 743 and 928 px tall for screens up to 867, 868–1047 and from 1048 px tall. The recruit row was only seen on
  the 928 px layout, so it only appears there.

- **Technology** (`countrytechnologyview`). EU4's `tables` list holds its three row windows
  (`countrytechnologyview_table_adm/dip/mil_tech`, 148 px each), stacked as EU4 fills them. Details:
  - The headers read "Administrative Technology" and so on, and the research box reads the next level, "Temples (4)".
  - The ship and land columns show the country's current units. For each kind, that is the newest unit the start
    level unlocks for the country's unit type (history `unit_type`, else the technology group), preferring the
    definition's `historical_units`. For France that gives Latin Medieval Infantry and Chevauchée, not the
    Halberd Infantry or Latin Knights unlocked at the same level.
  - The stat panel shows what technology adds, in EU4's formats ("2%", "+10%" in red, "+2.10" in green, "+5",
    "200"). Base values are left out, as EU4 does (combat width +5, accepted cultures 0, governing capacity 0).
    Military tactics is the exception, shown whole from the engine's 0.5 base, which no file defines.
  - Every value matched the live capture for France.
  - The military page's unit buttons and ship rows use the same unit names.

- **Ideas** (`countryideasview`). The page now matches EU4's at the start date:
  - **Slots:** EU4's eight idea-group slots (`countryideaview_ideagroupunlockitem`, 255×80) alternate between its
    two lists. Each locked slot names the administrative level that opens it, for example "Unlocked at" over
    "National Ideas (5)". `allowed_idea_groups` in the technology files is a running total, not an increment.
    These replace Mercator's own list of national ideas; the idea icons' tooltips still give each idea's
    effects.
  - **Traditions and ambition:** traditions show in EU4's format ("+20.0%", "+1.00"). The ambition is left out,
    as EU4 shows it only once every idea is taken.
  - **Modifier order:** EU4 orders modifiers by its engine's modifier table, not the script. That order sets the
    traditions' order and the modifier whose icon an idea shows: France shows manpower before diplomatic
    reputation, and land morale's icon for "Lessons of the Hundred Years' War". No script file records the table.
    Its names sit in `eu4.exe`'s string data in definition order, and the import reads them from there, read only.
    All seven contested pairs on the page agree with the live view. A missing executable falls back to script
    order.
- **Subjects** (`countrysubjectview`):
  - **Header:** EU4's icon sort buttons (opinion, income, tariffs, liberty desire, army size, bonus,
    "Interactions") replace Mercator's text headers.
  - **Rows:** each row uses EU4's `subject_item`: row tile, shield, the subject type's own `sprite` from
    `common/subject_types` (appanage's crown), and the name, then opinion, income, liberty desire and army size
    as "-" (not simulated).
  - **Order:** EU4 lists subjects in reverse country-tag order. France's live view shows Orleans, Foix,
    Bourbonnais, Auvergne, Armagnac, the reverse of both tag and history order. This rests on that one live view.
  - **Sizes:** EU4 sizes this view in code from its `scaling_large/huge_min_inc` position types. From 900 px tall
    the list grows by 148 px and the income panel moves down as much, from 1080 px by 328 px, with the _large and
    _huge background and list overlay. Mercator switches the three the same way. The huge layout's panel
    position matched the live capture.
  - **Overlord toggle:** EU4 hides it on an overlord's own view, so Mercator does too.
  - **Dropped:** Mercator's own type, development and province columns, which EU4 doesn't have. A row's tooltip
    still names its type.
- **Missions** (`countrymissionsview`). Checked against the live view of France (EU4 1.37.5, Domination not
  enabled):
  - **DLCs:** `has_dlc` now counts only the DLCs that EU4's own `game.log` says it enabled. Steam installs DLC data
    the player may not own; without a log, every installed DLC counts. France then shows its base tree, as the game
    does.
  - **Generic series:** a country's own series displaces a generic one only where their rows collide. France keeps
    the generic military and administrative series ("Build to Force Limit", "High Income") above its own series,
    which start at row 6 in slots 2 and 4.
  - **Greyscale:** at the start date no mission is complete, so missions with prerequisites draw in greyscale.
  - **Shields:** series with `has_country_shield` carry the country's shield at EU4's `country_icon` position.
  - **Scripted titles:** `[Root.GetName]` and `[Root.GetAdjective]` resolve ("Expand France"). Preview colour
    wrappers are dropped. Other script expressions still read "Branch chosen in play".
  - **Title:** the view is titled with the country adjective, "French Missions".
  - **Sizes:** from 900 px tall the tree grows by 155 px, and from 1080 px by 335 px, with the _large and _huge
    backgrounds (`countrymissionsview_scaling_*_min_inc`).
- **Page titles.** Every country page's title now sits at EU4's `window_title` position, centred over 512 px, as all
  the live captures show. It used to be left-aligned.
- **Disabled buttons.** EU4 draws them in greyscale at full opacity (the luma of the art; a locked idea slot's
  34 44 58 blue reads 43 43 43 in the live view). Mercator now does the same on every page, where it used to dim
  them.

Supporting engine changes: `mercator_max_viewport`, the counterpart of `mercator_min_viewport`; floating windows now
keep pixels their children draw past the declared window size; and list rows can bind leader frames
(`row_leader_type`, `row_leader_fire`, …).

## Not at parity

- **Technology gaps.** EU4 fills some elements in code, and these are not drawn:
  - the unlock icons inside the research box;
  - the monarch-power progress fill;
  - the required-institution icons in the headers;
  - the ahead-of-time percentage.
- **Ideas gaps.** In the capture, EU4 draws the first locked slot blue. That is probably the mouse hovering over it,
  but it is unconfirmed.
- **Missions gaps.** These are not drawn:
  - EU4's bottom row of country shields, which switches between the trees of the country and its subjects;
  - its own scrollbar art.
- **Outliner.** It matches EU4's three window-level elements but none of its entry templates.
- **Military layout below 1048 px.** The fort controls keep their huge-layout positions on the 590 and 743 px
  backgrounds. That is unverified, because only the huge layout was captured.
- **List rows.** Rows inside repeated lists are excluded; EU4 defines them as separate item windows.
- **Resolution adjustments.** The installed files define resolution adjustments (`*_scaling_large/huge_min_inc`
  position types), which the audit does not apply.
- **Interface scale.** At 3440×1440 the test suite runs Mercator at DPI 144 (1.5×), while the live EU4 frame is at 1×,
  so the two are not comparable at that size without matching the scale.
- **Live captures.** The economy, military, technology, ideas, subjects and missions pages have been checked against a live capture
  (`build-engine/ui-review/eu4-reference/eu4-economy.png`, `eu4-military.png`, `eu4-technology.png`, `eu4-ideas.png`, `eu4-subjects.png`, `eu4-missions.png`). The other pages rest on the installed
  files alone.
