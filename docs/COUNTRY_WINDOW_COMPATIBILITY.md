# Country window compatibility matrix

The management pages are the authored `country_window` in `assets/eu4-preview/campaign.gui`, on the
installed country views (`countrygovernmentview.gui`, `countrydiplomacyview.gui`,
`countryeconomyview.gui`, `countrymilitaryview.gui`, `countrytechnologyview.gui`, `countryideasview.gui`, `countryreligionview.gui`, `countrymissionsview.gui`, `countrycourtview.gui`, `countrysubjectsview.gui`, `countrytradeview.gui`, `countrystabilityview.gui`, `countrydecisionsview.gui`, `countryestatesview.gui`) and the `countryview.gui` tab strip. It opens from
the player's shield (as in the installed game) and fits below the top bar on small viewports.
Classifications as in [PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md).

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Tab strip (14 tabs) | `GFX_tab_court` ... `GFX_tab_estates` | all tabs; Government, Diplomacy, Economy, Military, Technology, Ideas, Religion, Missions, Court, all 14 active | | Graphical |
| Backgrounds, close, title | `GFX_*_view_bg*`, `GFX_closebutton2`, `window_title` | per page | | Graphical |
| Government type | `government_name` | government | country history | Historical |
| Starting government reforms | `icon_government_desc_1..3`, `government_desc_1` | reform icons (`government_reform_<icon>` sprites) with name and effects | `add_government_reform` in the dated country history (a new `government` clears them); `common/government_reforms` icons and modifiers | Historical |
| Government type icon, reform progress, absolutism | `government_type_icon`, `government_upgrade`, `absolutism_*` | none / "-" | | Simulation |
| Accepted and non-accepted cultures | `cultures_window` (`accepted_cultures_listbox`, `non_accepted_cultures_listbox`) | primary and `add_accepted_culture` cultures, then the nation's other province cultures, with development | country and province history (France: Francien 137, Gascon 26, Occitan 89) | Historical; sorting not implemented |
| Ruler, skills, heir | (court and diplomacy views) | ruler, skills, heir | dated ruler history | Historical |
| Primary culture | `primary_culture`, `monarch_cultures` | culture | country history | Historical |
| Diplomacy header: shield, religion, nation | `countryshield`, `religion_icon`, `label_nation` | | country history | Historical |
| Relations count, reputation, improve relations | `num_relations_*`, `reputation_*` | "-" dimmed | | Simulation |
| Relations and wars lists | diplomacy lists | repeated rows (kind, country) | start-date relations and wars | Historical |
| Realm development | (economy view) | tax, production, manpower totals | province history | Historical |
| Income, expenses, treasury, inflation | economy view | "-" | | Simulation |
| Province list | (ledger) | every owned land province by development | province history | Historical |
| Manpower, force limit, army tradition, professionalism | military view | "-" | | Simulation |
| Forts | | fortified provinces | derived fort levels | Derived |
| Leaders | military view | repeated rows | dated leader history | Historical |

## Technology

Tables at the installed `countrytechnologyview_table_*_tech` coordinates (three 536x148 tables from
(0, 115)). The installed game cannot be shown on this page without input, so positions follow the GUI
definitions and are not compared against a live capture.

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Level per tree | `current_tech_level` | `technology_*_level` | technology group `start_level` (`common/technology.txt`); no research is simulated | Derived |
| Current and next technology name | `tech`, `tech_research_name` | name; next on the dimmed research button | `<tree>_tech_cs_<n>_name` localisation | Derived |
| Next technology year | (tooltip) | research button tooltip | `year` in `common/technologies` | Derived |
| Tree bonuses (idea groups, efficiencies, trade, naval, unit fire/shock, morale, tactics, width...) | `tech_*_value` | cumulative values | `base_values` static modifier and `BASE_COMBAT_WIDTH`, plus `common/technologies` levels 0..n | Derived; other modifier sources are not applied |
| Ahead-of-time cost, power progress, innovativeness, institutions | `time_value`, `power_progress`, `innovativeness_text`, `institutions_window` | "-", empty frame, dimmed | | Simulation |
| Unit and government unlock icons | `tech_unit_*`, `tech_gov_*` | none | | Not implemented |

## Ideas

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| National idea group, shield | `unique_ideas_idea_title`, `unique_ideas_category` | title, shield | `common/ideas` group whose trigger is the tag (plus `is_revolutionary = no` / `is_revolution_target = no`, true at any start) | Derived |
| Traditions and ambition | `unique_ideas_start_*`, `unique_ideas_bonus_*` | icon and value; full text in the tooltip | `start` and `bonus` blocks | Derived |
| Seven ideas | `unique_ideas` (`countryideaview_uniqueideaitem`) | 64x64 icons, centred strip | idea blocks; icon is `ideas_EU4/<first modifier>.dds` | Derived; icon rule not verified |
| Idea progress | `idea_unique_progress` | empty frame | | Simulation |
| Idea groups | `ideagroups_listbox_*` | allowed count from technology; list of national ideas with effects instead of group slots | | Simulation (group choice) |

Modifier names use EU4's `MODIFIER_<KEY>`, `<KEY>` or `<key>` localisation. Whether a value shows as a
percentage is not in the definitions; Mercator treats whole numbers, yearly/monthly values and a few
known flat modifiers as flat amounts (`preview_modifier_is_percent`).

## Religion

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| State religion name and icon | `current_religion_name`, `current_religion_icon` | name, group, icon | country history; group from `common/religions` | Historical |
| Tolerance of the true faith, heretics, heathens | `val_tolerance_*` | values (own icon only) | `base_values` + state religion `country` modifiers + national traditions (France: 3 + 1 = 4, -2, -3) | Derived; other sources not applied |
| Missionary strength | `missionary_strength_value` | value | same sources (`global_missionary_strength`) | Derived |
| Religious unity | `religiousunity_value` | provinces of the state religion ("20 of 20") | province history | Historical stand-in; unity is Simulation |
| Province list | `province_listbox` (`countryreligionview_provincelistitem`) | every owned province with its religion and icon; other religions in red | province history | Historical |
| Unity column, conversion progress, send missionary, automatic missionaries | | "-", empty frame, dimmed | | Simulation |
| Change religion, secondary religion, schools | `convert_button`, `secondary_*`, `religious_school_*` | convert dimmed; others not shown | | Simulation |
| Religion-specific panels (papacy, piety, patriarch authority, aspects, deities...) and Defender of the Faith | `*_specific_window`, `defender_of_the_faith_*` | none | | Not implemented |

## Missions

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Mission grid (5 slots of 104x152 per tier) | `countrymissionsview_missions_gridbox`, `countrymissionsview_missions_entry` | scrolling list of tiers; frame, icon and title per mission | `missions/*.txt` | Derived |
| Which series | (engine) | every series whose `potential` holds at the start stacks in its slot; generic series only for slots with no national series | tag, `has_dlc` (names of the installed `dlc/*/*.dlc`), historical map setup and New World, no country flags, no revolution or tag change (`was_tag`), `primary_culture`, `culture_group` (`common/cultures`), `religion`, `religion_group`, `technology_group`, `government`, `has_reform` (starting reforms), and `capital_scope` continent/superregion/region/area | Derived; series needing HRE membership, emperorship, reforms or scripted triggers are skipped (undecidable). Of 665 nations owning land, 269 fill all five slots, 252 four and 144 three |
| Mission names | `mission_title` | `<mission>_title` localisation | | Derived; scripted names (`[Root...]`) of branch placeholders show "Branch chosen in play" |
| Prerequisites | `arrow_half_top`, `skip_tier`, `arrow_half_bottom_*`, `*_branch_out/in`, `skip_slot` (`gfx_arrow_*`) | the installed pieces at their entry positions: the line drops in the parent's slot, turns in the gap above the child's tier, crosses skipped slots and ends in an arrowhead; tooltip "Requires: ..." | `required_missions` within the shown tree | Derived; requirements outside the tree are not drawn |
| Frame, condition and reward sockets | `mission_icon` under `mission_entry_icon`, `mission_entry_conditions` (0, 7), `mission_entry_rewards` (70, 7) | picture under the frame, `gfx_mission_trigger` / `gfx_mission_effect` | | Graphical; their tooltips say conditions and rewards are not simulated |
| Conditions, effects, completion, branch preview buttons | `mission_entry_conditions/rewards`, `preview_branch_*` | tooltip notes | | Simulation |

France (Domination and Emperor installed) shows the Domination tree from `DOM_French_Missions.txt`,
starting with Liberate Normandy, Loire Valley Châteaux and Retake Gascony.

## Court

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Ruler name, dynasty, age, skills | `monarch_title`, `monarch_ruler_age`, `monarch_*_value` | as EU4, without the rank title | dated country history; age from `birth_date` to the start date (Charles VII de Valois, 41) | Historical / Derived |
| Heir name, age, skills | `monarch_heir_*` | heir banner, crown, row | same (Louis de Valois, 21) | Historical / Derived |
| Heir claim, personalities | `monarch_heir_claim`, `*_personality_list` | crown tooltip, "Personalities: -" | | Simulation |
| Consort | `monarch_queen_*` | "No consort recorded" | not in the SDK snapshot | Not implemented |
| Gender icons, abdicate, regency, support heir, disinherit | `*_gender`, `abdicate_ruler_button`... | none | | Not implemented / Simulation |
| Advisors | `abilities_listbox` | note | not in the SDK snapshot | Not implemented |
| National focus | `national_focus_*` | dimmed | | Simulation |

## Subjects

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Subject list | `subjects_listbox` (`subject_item`) | shield, name, type, development, provinces | `history/diplomacy` `dependency` (with `subject_type`) and `union` blocks active at the start date; type names from `<type>_title` | Historical |
| Sort by type, name | `sort_subjects_button`, `sort_name_button` | shown | | Graphical; sorting not implemented |
| Opinion, income, tariffs, liberty desire, army size | `relation`, `income`, `tariff_efficiency`, `liberty_value`, `armysize` | "-" (liberty column) | | Simulation |
| Subject type icon, interactions, military focus, treasure fleets | `subject_type_icon`, `interactions_*`, `subject_military_focus_window` | none | | Not implemented / Simulation |

## Trade

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Trade efficiency | `trade_efficiency_value` | value | `base_values` + national traditions + diplomatic technology (France: 2%) | Derived |
| Trade range | `trade_range_value` | value | technology `trade_range` x (1 + `trade_range_modifier`) (France: 200) | Derived; formula not verified |
| Merchants | (top bar) | in the `inland_merchant` row's place | `base_values` + traditions (2) | Derived; position is Mercator's |
| Trade steering, global trade power, mercantilism, privateers, income | `*_value`, `trade_income_from_trade_*` | "-" | | Simulation |
| Embargoes, transferred trade power | `trade_*_list` | "-" | | Simulation |
| Trade nodes | `trade_node_list_window` (`trade_node_item`) | nodes holding the nation's provinces, most first, home (capital's) node highlighted | province trade nodes (SDK trade network) | Derived; EU4 lists nodes with trade power, which may differ |
| Node power, value, merchants sent | `total_power`, `current_value`, `send_merchant` | "-" | | Simulation |

## Stability and expansion

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Overextension | `overex_progress_value` | value, uncored province count in the tooltip | development of owned land provinces without the nation's core (province history) | Derived; EU4's exact formula not verified |
| Governing capacity | `govcap_progress_value` | capacity | `base_values` + administrative technology (200) | Derived; usage is Simulation |
| Colonial range, colonial growth | `colonial_range_value`, `colonial_growth_value` | values | diplomatic technology (160, 25) | Derived |
| Stability, war exhaustion, disasters, states and territories, unrest, rebels, native policy, administrative efficiency | `stability_*`, `warex_*`, `disasters_box`, `States`, `base_unrest_value`, `revolters_listbox` | frames with "-" or dimmed | | Simulation |

## Decisions and policies, estates

Decisions and policies carry the installed art and slots but no data: Mercator does not evaluate decision
triggers and policies need chosen idea groups. Estates are listed where their triggers can be decided.

| Element | EU4 resource | Mercator | Status |
|---|---|---|---|
| Policy capacity and costs | `policies_window` (`*_capacity`, `*_cost`) | icons dimmed, "-" | Simulation |
| Policies list | `policies_window` | explanation (none at the start date) | Simulation |
| National decisions | `decisions_window` | explanation | Not implemented (trigger evaluation) |
| Estate land, crownland, agenda | `dev_share_*`, `crown_land_*`, `agenda_*` | headings, "-" | Simulation |
| Estates list | `estates_listbox` (`estate_item`: `GFX_estate_entry_new`, `GFX_estates_icons`) | the nation's estates with icon and name (France: Clergy, Nobility, Burghers); a note when some estate cannot be decided | Derived: `common/estates` triggers with starting reforms, their `custom_attributes`, `nomad`, culture, religion and DLC; `has_estate` resolved together; no estate state changes before the start |
| Loyalty, influence, privileges | `loyalty`, `influence`, `privileges_list` | "-", note | Simulation |

## Reusable features added

- `mercator_fit_offset = "fixed"`: fitting shrinks a window but keeps its offset from the edge.
- `page_*` and `management_open` conditions; repeated lists for relations, wars, leaders, provinces and ideas.
