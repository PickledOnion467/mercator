# Country selection compatibility matrix

The country selection screen is the authored root `mercator_lobby` in `assets/eu4-preview/campaign.gui`,
laid out on the installed `interface/frontend.gui` `lobby` window. Classifications as in
[PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md). The installed game's lobby
could not be opened as a live reference (the reference instance was in a campaign and is only observed
in the background), so placement follows `frontend.gui` coordinates.

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Left side panel | `GFX_lobby_left_bg` | `lobby_left_panel` | | Graphical |
| Bookmark list | `bookmarks_list` (254x287) | `lobby_countries`: every country, repeated rows with shield, name, development | country history | Historical (Mercator lists all countries; EU4 lists bookmarks) |
| Start date | `datewidget`, `GFX_lobby_date_bg` | `lobby_date` | scenario date | Historical; date arrows dimmed (a new import is needed) |
| Top banner | `GFX_lobby_top_bg`, `year_label`, `select_label` | `lobby_top` | scenario date | Historical |
| Map-mode buttons | `mapmode_*` | `lobby_map_modes` (Mercator's map-mode chooser) | | Mercator-specific |
| Right side panel | `GFX_lobby_right_bg` | `lobby_right` (moved below the clock) | | Graphical |
| Shield | `GFX_shield_thin` (`shield_frame.dds` + `shield_mask.tga`) | `lobby_nation_shield` | flag | Historical |
| Government rank | `GFX_government_rank_strip` (3 frames) | frame = country rank | country history | Historical |
| Religion | `GFX_icon_religion` | frame from `common/religions` | country history | Historical |
| Name, government | `selected_nation_label`, `selected_nation_status_label` | | country history | Historical |
| Ruler and skills | `selected_ruler`, `ruler_*` | | dated ruler history | Historical |
| Technology | `admtech/diptech/miltech` | start level of the technology group | `common/technology.txt` | Derived |
| Technology group icon | `GFX_tech_group_strip` | not shown | frame order not documented | Not understood |
| National ideas | `national_ideagroup_name`, `national_idea1..7` | group name only | `common/ideas` groups triggered by the tag alone | Derived (idea icons not shown) |
| Provinces, development, forts | `provinces_*`, `economy_*`, `fort_*` | | history and derived fort levels | Historical / Derived |
| Diplomacy | `diplomatic_listbox` | kind and country rows | start-date relations | Historical |
| Play | `GFX_big_button_232` | `lobby_play_button` (enabled with a nation) | | Verified by the live test |
| Ironman, observe, custom nation, random country, multiplayer tabs | | none | | Not implemented |

## Reusable features added

- `mercator_repeat`: a list whose first child is a row template, painted once per data row with
  scrolling, `row_*` bindings from a data provider, `mercator_argument = "row"` actions that carry the
  row's id, and reveal-on-select.
- A second authored root (`mercator_lobby`) rendered with the campaign pipeline: transparent surface,
  input only over visible art, external layout without recompilation.
- Buttons without art register as clickable areas (row hot spots).
