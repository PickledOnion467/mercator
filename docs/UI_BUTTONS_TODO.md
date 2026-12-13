# Buttons that do not work yet

What each button needs before it does what EU4's does. Gathered from assets/eu4-preview/campaign.gui:
every guiButtonType with no `mercator_action`, or one held off by `mercator_enabled_when = "simulation_available"`.
Of 305 buttons, 151 have no action. Kept up to date while the UI work goes on.

Kinds:
- **UI**: only the interface is missing (sorting, paging, opening a view). Can be done now.
- **Sim**: needs a mechanic the simulation does not have yet. It must come from eu4.exe or the game files and stay
  mod-aware.
- **Both**: a new view, plus a mechanic behind it.

## Top bar, ledger, menus

| Button(s) | Needs | Kind |
| --- | --- | --- |
| open_build_interface_button (shield, hammer) | EU4's macro build interface (buildings, units, cores across provinces) | UI + Sim |
| great_power_button (shield, banner) | Great powers view (ranking, scores, great-power actions) | UI |
| Mouse cursors besides normal.cur | selected, select_hint, friendly_move / attack_move / no_move over provinces with an army selected, build cursors | UI |
| button_timeline, button_nextsong, button_outliner (clock) | Timeline view, music playback, collapsing the outliner | UI |
| custom_mapmode slot: dynasty (empire, diplomacy, coalition and institutions now drawn) | Dynasty (case 0x21 of FUN_1412f0b40); institutions' stripes and picked-institution view; coalition's stripe pass 0x1e; diplomacy's warnings, federations, independence support and the +0x4a8 / +0x1948 cases need sim state Mercator lacks | UI + Sim |
| category_button_political / map / geographical / economical, history_button, menubar_modifiers_button, button_goto, button_pick_shortcut, OPENbutton | Map mode list window, history log, triggered modifiers view, go-to, hotkey picker, message log | UI |
| liberty_desire_topbar (subjects) | Liberty desire in place of power projection for a subject | UI + Sim |
| government_reforms (realm HUD) | Reform view is there; picking reforms needs reform progress spending | Sim |
| religion province list | EU4's list size, so it can take EU4's scrollbar (scrollbartype) without covering the frame | UI |
| ledger_bookmark_economy / trade / relations, ledger_index, ledger_prev / next | The other ledger pages (economy, trade, relations tables) and paging | UI |
| ingame_menu_load / save | Saving and loading a campaign | Sim (save format) |
| ingame_menu_options, messages, ai | Options, message settings and AI settings screens | UI |
| ingame_menu_statistics | Statistics screen | UI |
| outliner_options | Outliner section settings | UI |
| lobby_date_arrow_0 / 1 | Choosing another start date: a new scenario import for that date | Both |

## Country window

### Government

| Button(s) | Needs | Kind |
| --- | --- | --- |
| government_change | Changing government type (eligible types, costs, reform reset) | Sim |
| government_upgrade | Raising rank (cost in ducats and development check) | Sim |
| strengthen_government | Strengthen Government action (per-government mechanic: legitimacy, republican tradition, etc.) | Sim |
| government_modifier_view_button | The country modifiers view (list every modifier and its source) | UI |
| culture rows: select / promote / demote | Changing primary culture, promoting and demoting accepted cultures (diplomatic power cost, slots) | Sim |
| culture sort headers (name, star, development) | Sorting the culture lists | UI |

### Diplomacy

| Button(s) | Needs | Kind |
| --- | --- | --- |
| diplomacy feedback: trust and favors | Simulating trust (EU4 shows England's trust in France as 40 on day zero; Mercator shows 50) and favors | Sim |
| diplomacy feedback: Manage Attitude, Neutral / Friendly / Hostile / Threatened, join offensive wars | Setting the AI's attitude towards a country by hand | Sim |
| diplomacy feedback (own country): Provinces of Interest | Clicking a province on the map to add or remove it; clicking a row to go to it | UI |
| diplomacy actions: Favors category | Its actions (none are listed yet) | Sim |
| diplomacy header: attitude icons, score | The attitude icons beside another country's opinions (needs the hostile/outraged attitudes) and the country score | Sim |
| diplomacy_filter_1-5, search box | Filtering (neighbours, enemies, friends) and search in the opinion list (Name and Opinion sorting work) | UI |
| diplomacy opinion rows | Clicking a country opens its diplomacy view | UI |
| diplomacy relation rows, enemies, rivals | Clicking a shield opens that country's diplomacy view; the rival placeholders open the choose-rivals window | UI |
| diplomacy rivals (start) | The AI's first rivals chosen before the first day (EU4 shows enemies at day zero) and never for the player | Sim |
| diplomacy_create_vassals | Releasing nations as vassals | Sim |
| diplomacy_action_entry (all actions except Declare War) | Alliances, royal marriages, guarantees, improve relations, insults, claims, access, subsidies, vassalisation, etc., and the AI accepting or refusing them | Sim |

### Economy

| Button(s) | Needs | Kind |
| --- | --- | --- |
| economy_debase_currency, raise_wartaxes, combat_inflation, go_bankrupt | Those four economy actions | Sim |
| economy_repay_loan, repay_all_loans | Greyed until a loan exists (economy_has_loans); the repay action itself | Sim |

### Trade

| Button(s) | Needs | Kind |
| --- | --- | --- |
| trade_sort_shield, sort_name, sort_trader, sort_income_indicator, sort_income, sort_total_power, sort_current_power, sort_current_value, sort_send | Sorting the node list by each column | UI |
| promote_mercantilism | The action, and EU4's enable rule (FUN_1403f47a0) | Sim |
| trade_node_row_entry, trade_node_row_shield | Opening the node (goto_tradenode_button) | UI |

### Military

| Button(s) | Needs | Kind |
| --- | --- | --- |
| infantry / cavalry / artillery type buttons | Choosing a unit type from the unlocked ones | Sim |
| recruit general / conquistador / admiral / explorer, ruler / heir as general | Leaders: recruiting (cost, pips from tradition), assigning them | Sim |
| leader pip icons (fire, shock, maneuver, siege) | Sorting the leader list by pips | UI |
| mothball_all / activate_all forts, automatic_full_maintenance checkbox | Fort mothballing and the war maintenance setting | Sim |
| slacken_button (Cradle of Civilization) | Slackening recruitment | Sim |
| leader dismiss / detach | Dismissing a leader, detaching one from its army | Sim |
| naval_doctrine_button (Rule Britannia) | Choosing a naval doctrine | Sim |

The enabled states already follow eu4.exe (FUN_140fafb40, FUN_140fabbe0): recruiting needs the power to cover NCountry.PS_BUY_<kind> x (1 + leader_cost + general_cost/admiral_cost), the admiral a naval force limit of 1, explorer and conquistador may_explore. FUN_1409524d0's final cost adjustment is not modelled. Clicking does nothing yet.

### Missions

- Subject shields under the tree (countrymissionsview_country_list): clicking one should show that subject's mission
  tree; needs the view to take a country other than the player's.
- Mission completion: arrows and frames change when a mission completes; needs completed-mission state in the simulation.

### Decisions

| Button(s) | Needs | Kind |
| --- | --- | --- |
| Policy slots (adm/dip/mil, 3 each) | Choosing a policy (new_policy_window), active policies with their monthly POLICY_COST and modifiers | Sim + UI |
| decisions_row_execute | Taking a decision: run its effect; enabled now when `allow` holds | Sim |
| decisions_row_info | The requirements/effects tooltip (EU4 shows potential/allow/effect text) | UI |
| decisions_row_checkbox | The alert toggle (ignored-decisions list) | UI |

### Stability

| Button(s) | Needs | Kind |
| --- | --- | --- |
| stability_reduce_warex | Reducing war exhaustion (cost, monthly limit) | Sim |
| stability_overext_manage | The manage-overextension window (core all, sort columns) | UI + Sim |
| stability_native_policy_* | Native policies | Sim |
| stability_show_subject_revolts | Showing subjects' revolts in the rebel list (needs rebels) | UI + Sim |
| Disaster icons | Disaster progress and tooltips | Sim + UI |

### Religion

| Button(s) | Needs | Kind |
| --- | --- | --- |
| religion_convert | Changing state religion (the convert window and its cost) | UI + Sim |
| religion_defender_become(_emperor) | Becoming Defender of the Faith (FUN_140300b40 eligibility, cost) | Sim |
| religion_sort_* | Sorting the non-state-religion province list | UI |
| religion_province_send | Sending missionaries | Sim |
| religion_show_subjects_* | Including subjects' provinces in the list | UI |
| religion_automatic_missionary_* | Autonomous missionary assignment | Sim |
| Catholic window | Cardinals, curia controller, papal actions | Sim + UI |

### Technology, religion, court, subjects

Technology: technology_show_institutions now toggles the institution icons (EU4 opens institutions_window instead: UI).

| Button(s) | Needs | Kind |
| --- | --- | --- |
| technology_show_institutions | The institution view toggle | UI |
| religion_convert | Changing state religion | Sim |
| religion sort headers | Sorting the province list | UI |
| religion_province_send | Sending missionaries and conversion progress | Sim |
| court_extend_regency, abdicate, disinherit, support_heir | Those four court actions | Sim |
| court_focus_adm / dip / mil | National focus (also needed for the right monthly power: France starts on DIP) | Sim |
| subjects sort headers | Sorting the subject list | UI |
| release colony, subject military focus | Releasing colonial nations, subject focus | Sim |
| subject row (interactions_dropdown_button) | The selected-subject window: interactions, focus and tribute choices | Sim |
| toggle_overlord | The overlord view (a subject looking at its overlord; it also shows the striped list overlay) | UI |

### Estates

| Button(s) | Needs | Kind |
| --- | --- | --- |
| Privilege slots (privilege_button / privilege_frame_button) | Granting (the privilege list window) and revoking; the sim has preview_can_revoke_privilege and the AI's grant/revoke | UI + Sim |
| Crown land interactions (sale_of_titles, summon_the_diet, seize_land) | Using an interaction (the sim runs them for the AI); the enabled state from their triggers | UI + Sim |
| agenda_state | Going to the agenda's target and the agenda's effects text | UI |
| Estate row tooltips | Loyalty and influence breakdowns (EST_VAL_* terms) | UI |

### Peace window

| Button(s) | Needs | Kind |
| --- | --- | --- |
| peace_window_offer_tab | Offering terms, and the enemy AI accepting them | Sim |
| give up / return cores, cancel vassals, release nations, annul treaties, other treaties | Those peace terms | Sim |
| peace sort headers | Sorting the province list | UI |

## Armies

| Button(s) | Needs | Kind |
| --- | --- | --- |
| army_card_goto, army_next / prev | Moving the camera to an army, cycling armies | UI |
| army_card_leader | Assigning leaders | Sim |
| army_card_disband | Disbanding armies | Sim |
| split in half, detach for siege, detach damaged, conform to template | Splitting and detaching regiments | Sim |
| allow attach, attach, reorganize, consolidate, merge (card and selection) | Attaching, merging and reorganising armies | Sim |
| show siege | Opening the siege view from the army | UI |
| force march, attack natives, scorch earth, burn colony, hunt rebels, seize colony | Those army actions | Sim |

## Province window

| Button(s) | Needs | Kind |
| --- | --- | --- |
| province_history | The dated province history browser | UI |
| add_core | Fabricating claims, coring, abandoning cores | Sim |
| change_culture | Culture conversion | Sim |
| institutions | Embracing institutions | Sim |
| hire_mercenaries | Mercenary companies | Sim |
| province_objective | Setting objectives for allies | Sim |
| tax / production / manpower exploit, return province, client state, trade post | Already rule-gated; the actions themselves are not carried out | Sim |
| state: concentrate development, centralize, core all, view edicts | State actions and edicts | Sim |
| sort_state_devastation | Sorting the state's province list | UI |

### Alerts

| Button(s) | Needs | Kind |
| --- | --- | --- |
| alert banners under the flag | The alert checks from eu4.exe (ids, frames, categories and layout are traced; docs/UI_DAYZERO_FINDINGS.md "Alert icons"), then each banner opening its view | UI, Sim |
