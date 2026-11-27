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
| `country_economy` | `countryeconomyview.gui` | 0 / 16 | 38 | 0 | 38 |
| `country_military` | `countrymilitaryview.gui` | 1 / 8 | 118 | 3 | 117 |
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

## Not at parity

- **Built differently.** Economy, military, missions, technology, ideas and subjects were built as Mercator's own
  summaries rather than EU4's layouts, so few or none of their elements correspond. The outliner matches EU4's three
  window-level elements but none of its entry templates.
- **List rows.** Rows inside repeated lists are excluded; EU4 defines them as separate item windows.
- **Resolution adjustments.** The installed files define resolution adjustments (`*_scaling_large/huge_min_inc`
  position types), which the audit does not apply.
- **Interface scale.** At 3440×1440 the test suite runs Mercator at DPI 144 (1.5×), while the live EU4 frame is at 1×,
  so the two are not comparable at that size without matching the scale.
- **No live captures.** There are none of the country window pages, so their exactness rests on the installed files
  alone.
