# Country window compatibility matrix

The management pages are the authored `country_window` in `assets/eu4-preview/campaign.gui`, on the
installed country views (`countrygovernmentview.gui`, `countrydiplomacyview.gui`,
`countryeconomyview.gui`, `countrymilitaryview.gui`) and the `countryview.gui` tab strip. It opens from
the player's shield (as in the installed game) and fits below the top bar on small viewports.
Classifications as in [PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md).

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Tab strip (14 tabs) | `GFX_tab_court` ... `GFX_tab_estates` | all tabs; Government, Diplomacy, Economy and Military active, the rest dimmed | | Graphical; 10 windows not implemented |
| Backgrounds, close, title | `GFX_*_view_bg*`, `GFX_closebutton2`, `window_title` | per page | | Graphical |
| Government type | `government_name` | government | country history | Historical |
| Government type icon, reforms, absolutism | `government_type_icon`, `government_upgrade`, `absolutism_*` | none / not shown | | Simulation |
| Ruler, skills, heir | (court and diplomacy views) | ruler, skills, heir | dated ruler history | Historical |
| Primary culture | `primary_culture`, `monarch_cultures` | culture | country history | Historical |
| Accepted cultures | `cultures_window` | none | not in the SDK snapshot | Not implemented |
| Diplomacy header: shield, religion, nation | `countryshield`, `religion_icon`, `label_nation` | | country history | Historical |
| Relations count, reputation, improve relations | `num_relations_*`, `reputation_*` | "-" dimmed | | Simulation |
| Relations and wars lists | diplomacy lists | repeated rows (kind, country) | start-date relations and wars | Historical |
| Realm development | (economy view) | tax, production, manpower totals | province history | Historical |
| Income, expenses, treasury, inflation | economy view | "-" | | Simulation |
| Province list | (ledger) | every owned land province by development | province history | Historical |
| Manpower, force limit, army tradition, professionalism | military view | "-" | | Simulation |
| Forts | | fortified provinces | derived fort levels | Derived |
| Leaders | military view | repeated rows | dated leader history | Historical |

## Reusable features added

- `mercator_fit_offset = "fixed"`: fitting shrinks a window but keeps its offset from the edge.
- `page_*` and `management_open` conditions; repeated lists for relations, wars, leaders and provinces.
