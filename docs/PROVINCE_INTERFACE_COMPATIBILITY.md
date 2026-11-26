# Province interface compatibility matrix

Status of every significant element of the EU4 province view (`interface/provinceview.gui`) in
Mercator's external layout (`assets/eu4-preview/campaign.gui`, window `province_window`).

## How elements were verified

The reference was observed **in the background only**, at the user's request:

- Off-screen captures of the running EU4 window with Win32 `PrintWindow` (PW_RENDERFULLCONTENT).
  With the user's 1444 England campaign loaded and London selected, the owner's province view was
  captured at native 3440x1440 and compared with Mercator's owner view of London pixel for pixel
  (`build-engine/ui-review/eu4-vs-mercator-london-owned.png`).
- Tooltips could not be read: EU4 tracks the real cursor, and a posted `WM_MOUSEMOVE` raised no
  tooltip, so no further input was sent. Nothing was clicked or typed in EU4.
- Element identity, sprites and positions come from the installed `provinceview.gui`/`.gfx`; names
  and tooltip wording from installed `localisation/*_l_english.yml` (`HEADER_MILITARY`,
  `CONSTRUCTION_QUEUE`, `FORT_LEVEL`, `LAND_FORCELIMIT`, `BUILD_COST`, `BUILD_TIME`, `CLAIMS`, ...);
  rules from `common/buildings`, `common/static_modifiers`, `common/event_modifiers`,
  `common/centers_of_trade`, `common/prices` and `common/defines.lua`.
- Numbers were validated against the user's earlier native 1:1 capture of London (1444, EU4 at
  3440x1440): fort level 3, garrison 3000, building grid (castle, four free slots, lock at 30),
  cloth price 3.00.

## Classifications

- **Verified**: implemented and checked against the London reference capture.
- **Historical**: bound to scenario history (SDK or dated history replay).
- **Derived**: computed from installed definitions by a documented rule.
- **Graphical**: installed art drawn in the right slot, no data behind it.
- **Simulation**: needs a running economy/military/diplomacy model; drawn dimmed with "-" and a
  tooltip saying so (`mercator_enabled_when = "simulation_available"`, which never holds).
- **Not understood**: present in the installed layout but its meaning could not be confirmed without
  a live tooltip; left out.

## Header and landscape

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Province / area tabs | `GFX_province_tab_button` | `province_tab`, `area_tab` | province name, area | Historical, Verified |
| Banner | `GFX_provinceview_bg_new` / `_foreign_bg_new` | `province_chrome` | owner = player selects own art | Verified |
| Capital marker | `GFX_have_capital` | `capital_marker` | country capital | Historical, Verified |
| Main trade port marker | `GFX_have_trade_port` | `trade_port_marker` | shown for a coastal capital (observed for London; a player-chosen port is not simulated) | Derived (inferred from the live view) |
| Parliament seat | `GFX_have_parliament_icon` | `parliament_marker` | `seat_in_parliament` | Historical, Verified |
| Province, capital city name | `provincename`, `capitalname` | `province_title`, `province_capital_name` | `capital = "..."` | Historical, Verified |
| Area, region | `area_name`, `region_name` | `province_area_title`, `province_region_title` | geography | Historical, Verified |
| Close | `GFX_closebutton` (36x36 native) | `close_province` | action `close` | Verified |
| Landscape | `GFX_combat_terrain_*` | `province_landscape` | terrain | Historical |
| River indicator | `GFX_river_indicator_icon` | `river_indicator` | rivers.bmp indices 0..11 inside the province | Derived |
| Strait indicator | `GFX_strait` | none | needs map adjacencies | Not implemented |
| History button | `GFX_button_history` | `province_history` (dimmed) | history browser not built | Graphical |
| Active/inactive tab frames | `GFX_province_tab_button` (2 frames) | frame 0 both | unverified which frame EU4 uses | Not understood |

## Development

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Base tax/production/manpower | `development_button_*` (owner), `icon_*` (others) | `*_develop` (owner, dimmed), `*_icon` | base values | Historical, Verified |
| Total development | `GFX_development_icon` | `development_total_*` | sum | Historical, Verified |
| Develop actions | `development_button_*` | dimmed, tooltip | monarch power | Simulation |
| Development cost | `GFX_extra_development_icon` | `development_cost_*` ("-") | base cost known, modifiers not | Simulation |

## Economic and administrative column

| Element | Mercator | Status |
|---|---|---|
| Devastation, looting bar | `devastation_*`, `loot_*` ("-", dimmed) | Simulation |
| Tax / Production / Total income | `income_*` ("-") | Simulation |
| Unrest, likely rebels | `unrest_*` ("-") | Simulation |
| Local autonomy, +/- autonomy | `autonomy_*`, `*_autonomy` (dimmed, owner only) | Simulation |
| Terrain, province ID | tooltips of the landscape and the title | Historical |

## Demographics

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Core shields | `cores_box` | `cores_box` flow list, `core_shield_1..4` | history `add_core` | Historical, Verified (London) |
| Claim shields | `cores_box` | `claim_shield_1..4` (smaller) | history `add_claim` | Historical |
| Core / claim actions | `add_core_button` | `add_core` (dimmed) | | Simulation |
| Culture, change culture | `culture`, `change_culture_button` | `culture_value`, `change_culture` (dimmed) | culture | Historical / Simulation |
| Religion, missionary button | `religion`, `province_religion_button`, `GFX_icon_religion_small` | `religion_*` | religion icon frame from `common/religions` | Historical, Verified |
| Province modifiers | `modifiers` box | `modifiers_box` flow list (right) | `add_permanent_province_modifier`, picture `gfx/interface/ideas_EU4/<picture>.dds` | Historical |
| Institutions | `GFX_province_institutions_button` | `institutions` (dimmed) | spread is simulated | Simulation |
| HRE / trade company / client state buttons | `hre_button`, ... | none | meaning per state not confirmed | Not understood |

## Recruitment queue (owner's view)

| Element | Mercator | Status |
|---|---|---|
| Queue header | `queue_header` (`CONSTRUCTION_QUEUE`) | Graphical |
| Land / naval queue counts | `queue_land_*`, `queue_naval_*` ("-") | Simulation (no recruitment system) |
| Recruit regiments / build ships / mercenaries | `recruit_army`, `build_navy`, `hire_mercenaries` (dimmed) | Simulation |
| Owner block (foreign provinces) | `owner_shield`, `owner_name`, `capital_line`, Inspect owner, Country information | Historical (Mercator-specific inspection kept, shown only for provinces not owned by the player) |

## Military

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Manpower, supply limit, sailors | `manpower`, `supply`, `sailor` | `military_*` ("-") | | Simulation |
| Base manpower | dev row | `manpower_value` | | Historical |
| Effective fort level | `fort_number` | `fort_number` | buildings' `fort_level` + `capital_city.fort_level` + permanent modifiers | Derived, Verified (London 2+1 = 3) |
| Fort building | `building_fort` / `GFX_fort0` | `fort_building` / `no_fort_building` | highest `fort_*` building | Historical |
| Garrison | `garrison_value` | `garrison_value` | fort level x `GARRISON_SIZE` (defines), before country modifiers | Derived, Verified (3000) |
| Maintenance, lock checkboxes | `fort_maintenance_*` | checked / unchecked, dimmed | forts start maintained | Graphical |
| Fort defense | `defensiveness_*` | "-" | | Simulation |
| War score cost | `warscore_*` | "-" | | Simulation |
| Allied objective | `select_allied_objective` | `province_objective` (dimmed) | | Simulation |

## Trade

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Trade power, trade value, goods produced | `tradepower`, `tradevalue`, `goodsproduced` | "-" | | Simulation |
| Trade good icon | `GFX_resource_icon` | `goods_icon` | declaration order of `common/tradegoods` | Historical, Verified |
| Goods price | `resource_price_value` + gold icon | `goods_price` | `common/prices` base price (market changes not simulated) | Derived, Verified (cloth 3.00) |
| Trade node | `tradenode_button` (`button_type_1`) | `trade_node` | SDK trade network | Historical, Verified |
| Trade share chart, trade shield, trade post | `trade_pie`, `trade_shield`, `tradepost_button` | none | | Simulation |

## Buildings pane

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Pane, close, reopen tab | `GFX_provinceview_building_bg`, `GFX_closebutton`, `GFX_build_interface_building_tab` | `buildings_pane`, `close_buildings`, `open_buildings` | `toggle` action | Verified |
| Occupied slot | building art (`GFX_<key>`) | `building_slot_N` | history buildings | Historical, Verified |
| Free slot | `GFX_building_default` | `building_slot_N` | slots - buildings | Derived, Verified (London) |
| Locked slot + required development | `GFX_locked_building_slot`, `required_development` | `building_slot_N`, `building_slot_N_requires` | next development threshold of `development.allowed_num_of_buildings` | Derived, Verified (London: 30) |
| Demolish marker (owner) | `GFX_building_destroy` | `building_slot_N_demolish` (dimmed) | built slot in the player's province | Graphical, Verified position |
| Under construction, can-build overlays | `building_progress`, `building_canbuild` | none | | Simulation |
| Centre of trade | `GFX_center_of_trade_{coastal,inland}_N` | `center_of_trade` | history `center_of_trade`, coastal from map | Historical, Verified |

Building slots = engine base 1 + `city` (2) + floor(development x 0.1) + building and permanent
modifier `allowed_num_of_buildings`, capped at `MAX_BUILDING_SLOTS` (12). The engine base slot is
not in any installed definition: the installed rules give London 4, the native game shows 5 slots
and "5" in Province Values, so one base slot is assumed. This needs confirmation against another
province in a live session.

## Province Values

| Indicator (installed sprite) | Mercator | Status |
|---|---|---|
| Buildings allowed (`GFX_technologyView_show_buildings`) | `buildings_allowed_value` | Derived, Verified (London 5) |
| Construction Cost (`GFX_build_cost`) | "-" | Simulation |
| Construction Time (`GFX_build_time`) | "-" | Simulation |
| Naval Force Limit (`GFX_naval_forcelimit_icon`) | "-" | Simulation |
| Land Force Limit (`GFX_land_forcelimit_icon`) | "-" | Simulation |
| Governing Cost (`GFX_province_governing_cost`) | "-" | Simulation |

The names come from the gui element names and localisation keys; their live tooltips could not be
read because no campaign was loaded in the reference instance.

## Reusable GUI features added for this pass

`mercator_enabled_when` (data-driven disabled state), `mercator_country_binding` (shields from
country tags), `mercator_flow` / `mercator_flow_spacing` (packed icon and shield lists),
condition grammar `a&b`, `!a`, `collapsed:NAME` and any binding name (`ui::evaluate_condition`),
data-named sprites that may also be installed texture paths, and the `simulation_available`
condition for controls of systems Mercator does not model.

## Not verified

Live tooltips, hover and pressed states, enabled/disabled states of owner actions, active tab
frames, the meaning of the HRE/trade-company/client-state buttons, and every number marked
Simulation. These need a loaded EU4 campaign to observe.
