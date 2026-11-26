# Ledger compatibility matrix

The campaign ledger is the authored `ledger` window in `assets/eu4-preview/campaign.gui`, on the installed
`ledger.gui` geometry (1120x768, centred; background at (49, 100); table at (66, 234) with 32-unit
`GFX_ledger_item_bg` rows; bookmarks along y = 681). It opens from the ledger button where the installed
`minimappanel.gui` puts it, (-235, -35) from the lower right, and closes with its close button.
Classifications as in [PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md).

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Ledger button | `ledger_button` (`GFX_ledger_button`) | toggles the ledger | | Graphical |
| Window, background, close, header | `ledger_bg`, `close`, `ledger_header` | as installed | | Graphical |
| Nations table | `default_listbox` (columns built by the engine) | rank, shield, country, ruler, ADM/DIP/MIL, government, development, provinces; player highlighted | country and province history, sorted by development | Historical; column positions are Mercator's |
| Rulers missing from history | | "Not recorded", no skills | e.g. Poland (personal union) | Historical |
| Sorting, filters, text filter | `ledger_sort_buttons`, `filter_list`, `ledger_text_filter` | static headers | | Not implemented |
| Index, military, economy, trade, relations bookmarks; previous/next | `index`, `bookmark_1..4`, `prev`, `next` | dimmed | income, armies, trade and opinions | Simulation |
| Line graphs, pie charts, great projects | `ledger_linegraphs`, `ledger_piecharts`, `ledger_great_projects_bg` | none | | Simulation |

## Reusable features added

- `mercator_collapsed = "yes"`: a widget starts hidden; any `toggle` action naming it shows or hides it.
- `nations` repeated list: countries owning land, by development (`row_tag`, `row_ruler`, `row_adm`...).
