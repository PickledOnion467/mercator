# Ledger compatibility matrix

The campaign ledger is the authored `ledger` window in `assets/eu4-preview/campaign.gui`, on the installed
`ledger.gui` geometry (1120x768, centred; background at (49, 100); table at (66, 234) with 32-unit
`GFX_ledger_item_bg` rows; bookmarks along y = 681). It opens from the installed `minimappanel.gui` ledger button, drawn with the minimap at (-235, -35) from the
lower right, and closes with its close button.
Classifications as in [PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md).

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Ledger button | `ledger_button` (`GFX_ledger_button`) | the installed button, toggles the ledger | | Graphical, Verified position |
| Window, background, close, header | `ledger_bg`, `close`, `ledger_header` | as installed | | Graphical |
| Nations table | `default_listbox` (columns built by the engine) | rank, shield, country, ruler, ADM/DIP/MIL, government, development, provinces; player highlighted | country and province history, sorted by development | Historical; column positions are Mercator's |
| Rulers missing from history | | "Not recorded", no skills | e.g. Poland (personal union) | Historical |
| Sorting, filters, text filter | `ledger_sort_buttons`, `filter_list`, `ledger_text_filter` | static headers | | Not implemented |
| Index, military, economy, trade, relations bookmarks; previous/next | `index`, `bookmark_1..4`, `prev`, `next` | dimmed | income, armies, trade and opinions | Simulation |
| Line graphs, pie charts, great projects | `ledger_linegraphs`, `ledger_piecharts`, `ledger_great_projects_bg` | none | | Simulation |

## In-game menu

The installed `menubar.gui` `menu` window (473x524, centred, `GFX_menu`), opened by the installed
`menu_button` in the minimap bar.

| Element | EU4 resource | Mercator | Status |
|---|---|---|---|
| Menu button | `menu_button` (`GFX_menu_button`) | the installed button, toggles the menu | Graphical, Verified position |
| Load, Save, Game Options, Message Settings, AI Settings, Statistics | `menu_*_button` (`button_type_8`) | dimmed with an explanation | Simulation / Not implemented |
| Exit to Menu | `menu_resign_button` | returns to country selection | Mercator-specific (no game to resign) |
| Exit Game | `menu_quit_button` | closes Mercator | Verified |
| Close | `menu_close_button` (`button_type_6`) | hides the menu | Verified |
| Privacy Policy | `privacy_policy_button` | none | Not applicable |

The ledger and menu start hidden in every campaign (`mercator_collapsed`), including after returning to
country selection.

## Reusable features added

- `mercator_collapsed = "yes"`: a widget starts hidden (again at every campaign start and end); any `toggle` action naming it shows or hides it.
- `quit` action: closes Mercator.
- Minimap-bar buttons from the installed `minimappanel.gui` toggle authored windows named `ledger` and `ingame_menu`.
- `nations` repeated list: countries owning land, by development (`row_tag`, `row_ruler`, `row_adm`...).
