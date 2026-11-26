# Top bar compatibility matrix

Status of the campaign top bar (`assets/eu4-preview/campaign.gui`, window `realm_hud`) against the
installed `interface/topbar.gui`. Classifications are those of
[PROVINCE_INTERFACE_COMPATIBILITY.md](PROVINCE_INTERFACE_COMPATIBILITY.md).

Reference: an off-screen capture of the running EU4 campaign (England, 11 November 1444) at native
3440x1440, compared with Mercator in `build-engine/ui-review/eu4-vs-mercator-topbar.png`. Icons sit at
`topbar.gui` coordinates; value boxes are centred on the values measured in that capture.

| Element | EU4 resource | Mercator | Data | Status |
|---|---|---|---|---|
| Background, banner, envoy panel | `GFX_topbar_bg`, `GFX_topbar_banner`, `GFX_brown_bg` | `topbar_*` | | Graphical, Verified |
| Player shield | `GFX_shield_fancy` (maskedShieldType: `shield_fancy_mask.tga` + `shield_fancy_overlay.dds`) | `player_shield` (`masked_shield`) | country flag | Historical, Verified |
| Country name | `PlayerNationText` | `player_country` | country | Historical, Verified |
| Treasury, manpower, sailors, stability, corruption, prestige, legitimacy, power projection | `icon_*`, `text_*` | `*_icon` (dimmed), `*_value` ("-") | | Simulation |
| Merchants, colonists, diplomats, missionaries | `icon_merchant` ... , `text_*` | `*_icon` (dimmed), `*_value` ("-") | | Simulation |
| Administrative, diplomatic, military power | `icon_ADM/DIP/MIL`, `text_*` | `adm/dip/mil_*` ("-") | | Simulation |
| Current age | `GFX_age_frame_addon`, `GFX_age_button`, `GFX_icon_age_s`, `age_title` | `age_*` | `common/ages` start years vs scenario date; frame = age order | Derived, Verified (Age of Discovery) |
| Build overview socket | `open_build_interface_button` | `exit_campaign` (installed round close art) | Mercator's return to country selection | Mercator-specific |
| Government reforms | `GFX_government_reforms_button_base`, `GFX_government_reforms_button` | `government_reforms` (dimmed) | | Simulation |
| Great power button | `great_power_button` | none | | Simulation |
| Alerts row | `alerts_parent` | Mercator record pages and map tools occupy it | alerts need simulated state | Simulation |
| Realm development | (not in EU4) | shield tooltip | sum of province history | Historical |

## Reusable features added

- `mercator_frame_binding`: a sprite atlas frame chosen from data (age icon and frame).
- `masked_shield` style with `mercator_shield_mask` / `mercator_shield_overlay`: EU4's maskedShieldType.
- Floating windows take input only where their rendered art is opaque (alpha of the last frame), so
  the large, mostly transparent top bar no longer blocks the map beneath it.
- The top bar fits narrow viewports (`mercator_fit_margin` reserves the clock's width); the province
  window's fit margin clears the top bar.

## Not verified

Tooltips and hover states (EU4 reads the real cursor; no input was sent), the great-power and reform
button art states, and the pause banner's exact position.
