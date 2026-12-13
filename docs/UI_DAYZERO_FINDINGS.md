# Day-zero UI comparison: findings

Reference: EU4 started directly (`tools/eu4_ui/ui_session.ps1 -Target eu4 -Tag FRA`), France, paused 11 November 1444,
3440x1440 borderless, UI scale 1.0, English, no mods, all installed DLC. Mercator: `ui_session.ps1 -Target mercator
-Tag FRA` (MERCATOR_START_TAG), same size after F11. Captures are in `D:\eu4_ui_runs\ref3440` (EU4) and
`D:\eu4_ui_runs\merc3440` (Mercator); `compare_state_window.png` puts the state screens side by side.

Inputs that differ: EU4's camera position and zoom were not reproduced exactly (both centre on France; screens compared
are anchored windows, so the map behind them does not matter). EU4's state screen shows Nemours, Mercator's Paris: both are
in the Île-de-France area, so the state screen is the same.

## Province window, state tab (EU4 state_window), Île-de-France

`compare_state_window.png` is the first comparison; `compare_state_window_2.png` (Mercator `merc3440/34_state.png`) is
after the fixes below.

| Item | EU4 | Mercator before | Now | Kind |
| --- | --- | --- | --- | --- |
| Tab click | opens the state screen | did nothing (fixed in dd0abf1) | opens it | binding |
| Title | Capital State of Île-de-France | Territory of | Capital State of: the start's states are registered when the player takes a country (EU4 has them from its setup); the simulation is unchanged | simulation timing |
| State income | 2.44 | 2.60 | 2.44 (a state pays state maintenance) | follows from the title |
| Governing capacity | 0.54 | 13.50 | 0.54 | follows from the title |
| Edict box, prosperity gauge, header buttons | present | missing | edict box, gauge and strip with Mandate of Heaven on a state; concentrate development and centralize state with Leviathan; core all always; make/abandon state shown for everyone, enabled for the player | layout |
| Trade company investments | not shown | shown | EU4's predicate (FUN_140ad71b0): Dharma and a province of the player's trade company in the area, not region membership | condition |
| Row order | Chartres, Nemours, Paris, Valois | Valois, Paris, Nemours, Chartres | as EU4 (sorted by the player's core, insertion sort reverses area order) | formatting |
| Owner scroll on Valois (owned by Orléans) | none | shown | none: the scroll is a core of the player | binding |
| Unrest column | -8%, -8%, -11%, -7% (green) | -8.0 ... (white) | -8%, -8%, -8%, -7%, in vic_18's own green | formatting; Paris's extra -3 is open (below) |
| Fort column | 0 printed | blank for 0 | 0 printed | formatting |
| Devastation column | 0% (yellow) | blank | 0% (yellow) | binding |
| Name and Culture headers | centred text | missing | centred (a button's text is centred unless it has a format) | layout |

Still different:
- Paris unrest: EU4 -11%, Mercator -8%. Static modifier `friendly_regiments` (local_unrest -1 per friendly regiment) is
  not simulated; France's army in Paris would explain the -3. A simulation item.
- EU4's income label shows the owner's flag inline (STATE_INCOME_LABEL "State Income (@$OWNER$):") and a ducat icon after
  the value; Mercator's text renderer has no inline icons, so it prints the country name.
- EU4's title colours the area name (§Y); Mercator colours only whole values.

## Province window, province tab (Paris)

EU4 reference `ref3440/03_province_window.png`; Mercator before `merc3440/03_province_window.png`, now
`merc3440/38_province.png`; side by side in `compare_province_window_3.png`.

| Item | EU4 | Mercator before | Now | Kind |
| --- | --- | --- | --- | --- |
| Unrest | 0.0 (yellow) | -8.0 | 0.0: EU4 floors the province view's unrest at 0, one decimal cut, §Y (FUN_140a13e30) | formatting |
| Autonomy | 0.0% | - | 0.0% (§Y, within the capital's maximum; FUN_141373fd0) | binding |
| Tax / production / total | 0.69 / 0.48 / 1.17 (green) | 0.70 / 0.48 / 1.18 (white) | 0.70 / 0.47 / 1.17 in green: two decimals cut, §G above 0 (FUN_141381ca0); the 0.01 gaps are simulation | formatting; values |
| Trade power / value / goods produced | 17.5 / 5.65 / 1.61 | blank | 17.5 / 5.64 / 1.61 (FUN_141371e40's formats) | binding |
| Devastation, loot bar | 0.00%, green bar | blank | 0.00% ("%.2f%%") and loot_bar.dds filled by the province's loot | binding |
| Construction cost | 0.0% | - | 0.0%: build_cost + local_build_cost, one decimal cut, §G at or below 0, §R+ above (FUN_141390880) | binding |
| Construction time | -8.0% | - | 0.0%: same format; the gap is simulation (below) | binding; simulation |
| Governing cost | 0.2 | - | 0.2: the province's share of governing capacity, one decimal cut (FUN_140a2e6a0) | binding |
| Development cost | 65 | 68 | 68: bound to the improve cost; the gap is simulation | simulation |
| Fort defence | 1% | - | 0%: local_defensiveness + the owner's defensiveness, whole percent, §G/§R (FUN_141371220); the 1% is a defensiveness modifier Mercator does not apply | binding; simulation |
| Garrison | 1000 (white) | green | white | colour |
| Maintenance checkboxes | hidden in Paris | shown | hidden: EU4 shows them only for a province with its own fort building (FUN_1413728c0) | visibility |
| Free building slots | green outline | none | GFX_building_canbuild_unique when the player controls the province and any building passes the build check (FUN_14138cb00; below) | feature |
| War score cost | 40% | - | 30%: FUN_140a18540 with the player as demander (shared with the peace AI's province cost), whole percent; the gap is Notre-Dame, since Mercator has no great projects (GREAT_PROJECT_WARSCORE_COST_MODIFIER 33%: 30 x 1.33 = 40) | binding; simulation |
| No Objective, siege view | straight 148x32 button; siege icon greyed | dim event button; no siege icon | GFX_button_straight_148_32 at EU4's spot; GFX_button_show_siege, enabled only during a siege | layout |
| Manpower | 2,100 | 1,750 | unchanged | simulation |
| Trade post button | greyed button beside the node leader shield | none | tradepost_button with Res Publica (FUN_140975a60, flag 0x14233fed4); FUN_1403d8680 refuses non-merchant republics ("Only a merchant republic can create a trading post."); trading posts are not simulated, so it stays disabled | feature |
| Development buttons | tax, production and manpower buttons enabled; cost icon in colour | all greyed (gated on an always-false "simulation_available") | enabled per FUN_1403e6ec0: owned and controlled, not besieged, core, the type not above the other two combined, power at least the cost; refusals carry EU4's IMPPR_* texts; cost icon no longer dimmed. Not modelled: the subject branch and the per-type scripted triggers | rule |
| Settlement growth checkbox | portrait checkbox after total development | none | EU4's "Promote Settlement Growth" (settlement_growth_checkbox, a colonist adding development); Mercator has no colonists | feature |
| History button | coloured | greyed | Mercator has no province history window | feature |
| Header icons | capital crown and main trade port crate, 36 px apart | crown only | GFX_have_trade_port with Wealth of Nations in the player's main trade port (FUN_14134a530). The trade port is the capital, coastal or not: all 901 countries in the 1444 save have trade_port = capital. Icons moved to EU4's spacing | rule; layout |
| Return province, client state | two greyed buttons under Autonomy | none | GFX_return_province_button / GFX_client_state_button in the player's provinces with Common Sense / Art of War (FUN_141373fd0, FUN_141373550); disabled with EU4's capital reasons (FUN_1409fdef0, FUN_1403dd270); neither action is simulated | feature |
| Exploit development bars | red, grey, red | none | GFX_exploit_button under each development button, shown with Cradle of Civilization (FUN_141373fd0); enabled by FUN_140407350's checks: owned, core, not occupied or besieged, base value 2+, production also needs sailors (Paris has none: grey). The cooldown and per-type scripted triggers are not modelled | feature |
| Trade pie | ~25% red | none | drawn (new `mercator_pie` widget): the share of the node's ducats leaving it, outgoing / (local + incoming), whole percent, red (0.65, 0.23, 0.23) against green (FUN_141371e40; PART_OF_OUTGOING). Mercator sends about 40% out of Champagne: the gap is the trade simulation's retention | feature; simulation |
| Trade shield | France | none | the node's trade power leader (TRADE_POWER_LEADER) on GFX_shield_small | binding |

The green outline's rule for built entries is traced (build check, no missionary, cost within the treasury, nothing
under construction). Which building a free slot's entry holds is not: EU4 outlines Paris's free slots with 66 ducats,
when only fort_15th (200 ducats) passes the check, so Mercator outlines free slots without the cost test. EU4 also
pulses the outline's alpha; Mercator draws it steady.

Simulation findings from this page (not fixed in UI work, since they change simulated results):
- Tooltip line breaks (fixed): the pinned SDK's script lexer reads a backslash as an escape, so `\n` in authored
  tooltips arrived as "n". The layout now writes `\\n`, which arrives as a backslash and n, and the layout parser turns
  that into a line break (tested in mercator_ui_runtime_tests).
- DLC list: this install's game.log and the 1444 save both count Art of War and Common Sense as enabled, but the
  install has no dlc/*.dlc file for them, so Mercator's default `active_dlcs` (the .dlc files filtered by the log) leaves
  them out. Every `has_dlc = "Art of War"` / `"Common Sense"` check is then false in default runs (studies that set
  MERCATOR_DLCS to a save's meta file are unaffected). The return-province and client-state buttons show only with
  MERCATOR_DLCS until this is fixed.
- The likely-rebels shield beside Unrest (likely_rebel_shield, FUN_141376420 over FUN_140a25590) needs rebel factions,
  which Mercator does not have.
- The province modifier box shows two icons in EU4 for Paris; the save gives Paris no modifiers, so they come from a
  source not identified yet (the box's fill code is not reached by name).
- Construction time -8.0%: the static modifier `provincial_tax_income` (common/static_modifiers, scaled per point of
  base tax) gives local_build_time -0.01 per point, so Paris's 8 base tax is -8%. Mercator does not apply that modifier
  in `eu4_preview_economy.hpp` (local_build_time comes from buildings, event modifiers and the trade good only), so
  building months are slightly long. The same modifier carries regiment_recruit_speed, local_great_project_upgrade_time
  and local_institution_spread.
- Development cost 68 against 65, and fort defence 0% against 1%: not traced yet.

Still missing in Mercator (layout or features): the Great Projects panel (Notre-Dame, Versailles)
(shown behind an unidentified check, FUN_140975a60; Mercator has no trade posts). The pie's glass overlay blends darker
than EU4's.

## Top bar

`compare_topbar_2.png` (Mercator `merc3440/36_topbar.png`).

| Item | EU4 | Mercator before | Now | Kind |
| --- | --- | --- | --- | --- |
| Stability | +0 | 0 | +0: whole part, §W+N from 0, §R-N below (FUN_141435530) | formatting |
| Corruption | 0 | 0.00 | 0: rounded up, 100 shown as 99 until exact (FUN_140325070) | formatting |
| Prestige | +8 | 9 | +9: whole part, §W+N / §Y0 / §R-N; 9 against 8 is a value | formatting; value |
| Envoys | 0/2, 0/0, 3/3, 1/1 (free/total, coloured) | 2, 0, 3, 1 | 1/2, 0/0, 3/3, 1/1 (FUN_141431dd0); EU4 places both starting merchants, Mercator one | formatting; simulation |
| Treasury, manpower, sailors | 66, 11,798, 335 | 50, 29,338, 2,819 | unchanged | simulation / day zero |
| Monarch power | 84 / 98 / 84 | 98 / 70 / 98 | unchanged | simulation / day zero |
| Power projection | +17 | - | unchanged: the total (great power rank, rivals) is not computed | simulation |
| Alert icons below the flag | shown | missing (Mercator shows its diagnostic map buttons there) | unchanged | layout |
| Whole top bar | topbar window at y = -1 | 1 px low | at y = -1 (topbar.gui); banner, icons, envoys, shield align at 0,0 against 01_map_hud | layout |
| Shield glow | orange great-power frame | missing | GFX_shield_fancy_great_power_glow with Rights of Man or Emperor for a great power (FUN_141435530, FUN_1407cf050); EU4 pulses it ((sin 1.3t + 1) / 2 scaled by SHIELD_GLOW_RANGE, FUN_141435450), Mercator draws it still at the 0.95 measured on the capture, so a mod's SHIELD_GLOW_RANGE is not followed | layout; animation |
| Shield buttons | build (hammer), reform disc (crown), great powers (banner) | red X (exit), white disc (the hover-only base_white sprite drawn as art) | EU4's open_build_interface_button, government_reforms_progress (green over red by progress / next cost, whole percent) and great_power_button_base / great_power_button (Rights of Man or Emperor); exit stays in the in-game menu | layout |
| Clock second row | score "0" (§G) and rank "4th" with GFX_icon_score | "Paused · Speed 2" status text | icon_score, text_score, text_score_rank from speed_controls.gui; score is not simulated so both texts show "-" (FUN_1414321d0: score = age scores + score total in thousandths; rank = 1 + countries with a higher score, observers, rebels, pirates and natives skipped) | simulation |
| Clock buttons | timeline (eye), next song, achievements (grey), outliner | missing; clock cut at 89 px | button_timeline, button_nextsong, button_achievements (disabled: FUN_141435160 needs Steam), button_outliner; clock surface 106 px (date_bg art extent) | layout |
| Top bar numbers | right-aligned to x + maxWidth, text from the box top + border (topbar.gui) | 2-3 px high, padded numbers 4-5 px left, treasury centred in its own box, name and age 3-4 px left | topbar.gui boxes on all 17 texts; numbers showing EU4's values match to the pixel, the rest differ only by their digits | layout |
| Centred text | half pixel rounds right | rounded left (1 px left of EU4 on the Paused banner and envoy counts) | rounds right in every centred bitmap-font text | layout |
| Envoy counts font | vic_18 (topbar.gui names ToolTip_Font then vic_18; the later key wins) | ToolTip_Font for three of the four | vic_18 | layout |
| Power projection | frame segment, sword, "+17" | the bar ended at the sword, "-" in grey | GFX_topbar_liberty_overlay and the value (FUN_141434650: whole points, §W+n / §Y0 / §Rn), shown for non-subjects (FUN_1414353c0); Mercator's value is 0 at day zero because it only sums the dynamic entries (rivals, events), not the standing sources such as great-power rank (FUN_1403cf480 not traced) | simulation |
| Treasury tooltip | CASH_IRO / 14 dashes / CASH_DRO and last month's ledger lines in tiles_dialog | Mercator's own box and approximate text | FUN_140333750's text and slot rules (income slots 9-11, 13, 14 and expense 11-14, 16-20, 28, 32, 35, 36 left out), EU4's ToolTip box from core.gui (tiles_dialog sliced at borderSize 18, vic_18, wrapped at maxWidth - 4 x border: inferred from the capture); values differ where the simulation does (treasury 26.65 vs 66.48, trade 4.71 vs 5.40, army upkeep 8.03 vs 7.81); the box is placed under the control, EU4's follows the mouse | layout; simulation |
| Country window title and ledger headers | vic_29s: the font's own bitmap carries the shadow | Mercator added a second drop shadow (darker, wider) | mercator_shadow removed from the three vic_29s titles; the window title now matches pixel for pixel on Court, Government, Diplomacy and Economy | layout |
| Government tab: cultures | culture names 4 px in (gov_view_cultureviewitem borderSize 4); Non-Accepted header centred in x 317 + 180; headers 1 px higher; government crown 1 px up-left | names 2 px in; Non-Accepted header 15 px left (230-wide box); headers and crown 1 px low | moved to countrygovernmentview.gui geometry; all now at 0,0 | layout |
| Economy tab | twelve income rows ending in Knowledge Sharing; Gold 0.00; names, headers, percentages and Balance at the capture's pixels | eleven rows; Gold "-"; names 2 px left (a box left of the list's edge is clamped to it), headers and percentages 4 px left, Balance 4 px left and 2 px high | Knowledge Sharing row added; Gold bound to the ledger's gold; all texts moved; every text now at 0,0. Vassal income (EU4 3.09, 35.0%) and the expense figures differ in simulation | layout, simulation |
| Ideas tab | slot texts "Unlocked at\n<level> (n) " centred at x + border + maxWidth/2 with the trailing space; idea icons | texts 4 px left (line 2: 2 px); icons 1 px right; shield 1 px high | CV_IDEAS_UNLOCK_ADM_LEVEL / CV_IDEAS_GROUP_UNLOCK from the localisation; texts +4 px; icons and shield moved; every text at 0,0 | layout |
| Diplomacy sub-tabs | three tabs (actions, opinions, feedback); the chosen one stays for the next country; actions inert for the player's own country | tabs not clickable; feedback empty | new captures 09_diplo_* (own feedback and actions, England's actions, feedback, opinions). Feedback: own country lists "Provinces of Interest" (its cores others own, in the order history adds them: undated by province id, then dated; France: Caux, Caen, Bordeaux, Maine, Alençon, Cotentin, Labourd); another country shows trust and favors bars (full, the marker moves), Manage Attitude, the four attitude checkboxes and join offensive wars. Actions list at diploaction_list geometry (26 px rows, list_button / diploaction_sub_buttons, red Declare War when war cannot be declared, Favors category). All widgets at 0,0. Open: trust 40 vs 50 (not simulated), Favors category's actions | layout, sim |
| Diplomacy header | ruler "King Charles VII de Valois" with the AI-personality icon ("?" for the player), gender icons, white skills; envoy boxes 7/7, +2.00, +4% (own country) or the two opinions (another); heir "Age: 21 Claim: Stron ..."; tech-group icon; grid: 2 accepted cultures, prestige 8, spy "-", men 25k, ships 14, manpower 11k | none of these drawn or placeholders; texts 4,3 px off (borderSize); name 16 px right | all from eu4.exe FUN_140efd450 / FUN_140efa000: title + name (name alone past 32 characters), relations in use (alliances, marriages, guarantees, subjects whose type takes_diplo_slot) / diplomatic_upkeep, reputation 2 decimals below 10.0, improve whole percent, HEIR_INFO, men and manpower in whole thousands, label_nation 20 px left without a secondary religion; EU4's " ..." cut (FUN_14159ec30) and maxWidth - 2 x borderSize; the country tabs captured with the start armies. Every text at 0,0 on France and England. Also fixed: has_reform holds for the government's basic reform, culture = X in a country scope, an unset rank titles a kingdom (England had no "King"). Open (start values, not layout): improve relations +29% vs +4% (Mercator's France starts with a diplomat advisor, EU4 none), manpower 25k vs 11k, England's opinions -124/-116 vs -102/-51; England's AI personality is a random draw (balanced vs capitalist); attitude icons beside the opinions not drawn (hostile/outraged not decided); score "-" (not computed) | layout, sim |
| Country window tabs | ornamented dividers between the tab icons | missing | GFX_tab_detail at countryview_tabs geometry | layout |
| Military tab | unit rows, Army/Navy header, leader names, the mothball buttons and leader-recruit buttons; professionalism markers | values, ship names, leader names 2 px low; buttons 2 px high; markers 2 and 4 1 px right | moved to the capture; markers in eu4.exe's fixed point (FUN_140fac8b0: level in 1/32768ths read back as thousandths, x 483 / 1000). Every text at 0,0. Open (start values): 19 infantry vs 18, army tradition 2.58 vs 2.76, morale +10% vs +1.7%, 26/35 vs 25/35, 5/5 vs 4/4 | layout |
| Missions tab: title wrapping | "Retake Gascony" on one line; the first line of a two-line title half a space left | "Retake / Gascony" on two lines; first lines 2 px right | EU4 measures a word with the space after it (the pair must fit, up to maxWidth) and keeps that space on a broken line, so a centred line sits half a space left; a last word has no space, so "Retake Gascony" at exactly 90 fits. Applies to every wrapped text. Every Missions title at 0,0 | layout |
| Button labels (every view) | label at half the button less half the text, each halved down; a leftover half pixel down the button goes below | centred with the half pixel to the right and above: "Manage", "Boost", the Subjects "Name" 1 px right, sort-button labels 1 px high | measured on standard_button_105 (05_country_tab_9), sort_button_128 / sort_136 (_tab_12, _tab_4), military_view_change_unit (_tab_11) and culture_name_sort (_tab_1); no other capture moves | layout |
| Subjects tab | "Name" / "Interactions" white (buttonFont vic_18); colony and vassal tariff percentages | gold; 4 px right | buttonFont from countrysubjectsview.gui; the right-aligned value ends at maxWidth + borderSize. Open: vassal income 3.08 vs 3.09 | layout |
| Stability tab: Boost | greyed at the start | enabled | not layout: Mercator lets France boost stability on day one where EU4 does not (cost or condition not matched) | sim |
| Economy tab: inflation, war exhaustion, development | values 4 px in (borderSize 4) | 4 px left | positions carry EU4's border inset | layout |
| Estates tab: window title | "Estates" 3 px left of the other views' titles | 3 px right | countryestatesview sits 3 px left of the other views (its header at +4 rather than +7); the Estates page has its own title widget | layout |
| Technology tab: next-level item icons | each icon centred in its 32 x 32 item window (tactics 24 px 4 px in; land morale 64 px at 0.5 flush) | both at one fixed inset (tactics 2 px up-left, morale 2 px down-right) | inset from the sprite's size and scale per item (tech_<tree>_item<k>_offset) | layout |
| Trade tab: merchants | a merchant in Bordeaux, none in Champagne; values 2.70 / 0.86, 531 / 196 | a merchant in Champagne; 2.35 / 0.81, 742 / 204 | not layout: the starting merchant placement and node values differ | sim |
| Technology tab | right-hand values end at x + maxWidth; each research box shows the next level's items (Temple; Marketplace, trade range; tactics, morale) at 0.6 / 0.5 / 1 scale, smoothly filtered | values 4 px left (a right border was subtracted); no items; scaled sprites drawn nearest-neighbour (a 0.6 building kept a bright gold frame) | 19 right-aligned boxes fixed; tech_researchitems added from common/technologies (buildings, units, modifiers, may_* flags; order inferred from the gui's item windows and the capture; unit strip frames inferred; government unlocks not shown); downscaled plain sprites now area-averaged. Items within 10 levels of the capture (34 before) | layout, rendering |
| Court tab: national focus | France on DIP (history national_focus = DIP): DIP button checked, gains 6/7/6 a month, all three buttons enabled | no focus read from history, so France fell to the AI default ADM: 9/4/6; buttons disabled ("not simulated") | history national_focus imported (ten 1444 countries); the buttons show frame 2 on the focus, set it or remove it (current focus) with the NAT_FOCUS_YEARS / NAT_FOCUS_YEARS_RANK cooldown; gains use NAT_FOCUS_INCREASE / DECREASE instead of literals. How eu4.exe joins the NAT_FOCUS_* tooltip texts is not traced | data, rules |
| Court tab: placement | ages and claim, second personality slot, advisor gains, advisor rows 86 px apart | ages and claim 4 px right, second personality 2 px right, gains 1 px right, advisor rows 87 px apart (row 3 2 px low) | moved; every text on the tab now at 0,0 (automatic text matcher) | layout |
| Court tab: other differences | Dauphin and Queen personality icons; claim 95.42 | different icons; 95.00 | personalities are rolled at the start and claim strength is not simulated | simulation |
| Province window placement | backdrop gold edge at x 0, icons and labels at the 03_province_window capture's pixels | backdrop 10 px right and 1 px low; icons and labels 1-11 px off, piece by piece (hand-placed) | 27 sprites, 20 labels and the buildings backdrop moved to the capture (each sprite template-matched, each label matched against Mercator's own rendering); every match now at 0,0. Content that differs between Paris (EU4) and London (Mercator) - fort, parliament, owner buttons, great projects - is not measured | layout |
| Province window, own province (Paris) | buildable slots glow over the building icon; slots at the backdrop's squares; Return Province and Create Client State buttons, disabled | glow under the icon (hidden by its gold frame); slots 6 px right, 2 px low; the two buttons missing | glow moved after the building (provinceview.gui building_progress_entry order); slots moved (-6,-2); the buttons were missing because Common Sense and Art of War have no dlc/*.dlc file in this install, so EU4's game.log "Enabled" lines now count as active DLC too (also adds American Dream, Purple Phoenix, Rights of Man, Star and Crescent, Women in History). All now at 0,0 | layout, data |
| Province window, Paris: still different | rebel shield next to Unrest (likely_rebel_shield); two province modifier icons in the modifiers box; Great Projects pane (Notre-Dame, Versailles); locked slot art slightly warmer (R x1.35); Mercator queue and book button states differ | not drawn / different | likely rebels, province modifiers and great projects are not simulated; the locked-slot tint is not traced | simulation |
| Paused marker | none (speed_indicator shows the paused frame) | gold bar under the date | removed | layout |
| Paused banner | topbar.gui pause_window: the 406 x 67 GFX_pause_banner at (1517, 84), "Paused" in vic_22 | a 128 x 25 squeezed banner at y 118 | EU4's geometry (CENTER_UP -203, 100 in the topbar at y -1); banner at 0,0, text 1 px left of EU4 (EU4 rounds centring up) | layout |
| Under the name bar | alert icons (one red, five green) | Mercator's Map modes / Fit world / Terrain map buttons | not changed: EU4's alerts (alerts_parent) need their conditions; Mercator's buttons are its only route to terrain and fit-world | layout; simulation |
| Minimap picture | parchment with only France's discovered world: known land olive, known sea pale blue, camera rectangle, unit dots | the whole minimap.dds world | not changed: eu4.exe replaces minimap_pic with its own widget (FUN_1410b67e0, made in FUN_141248970, reads `minimap_size`) that draws from the map and discovery; not traced yet | layout; simulation |
| Outliner "+" | enabled (gold) | disabled (grey) | enabled; its configuration window is a TODO | layout |
| Outliner sections | Diplomats, Merchants, Armies, Navies, Estates (FUN_1412adbc0 order) | Diplomacy (relations), Leaders | EU4's sections; Diplomats show ENVOY_FREE and names (given name from monarch_names, weight-0 names included, surname from leader_names; the generator is not traced, so names differ: Mercator picks evenly from a fixed per-country sequence) | layout; names |
| Outliner merchants | Bordeaux "0.86¤ to C…", Valencia "Collects 0.00¤", each with an outliner_action icon | Champagne "Collects 2.35¤" | INCOME_IN_TRADE2 / TRANSFER_IN_TRADE2 with node_collected / node_steered (FUN_1412bea50); EU4 places both starting merchants elsewhere (simulation, see Envoys); the action icon is GFX_outliner_action frame 18, at the capture's pixel | simulation |
| Outliner armies and navies | Armée royale 14,000, Armée des Flandres 11,000; two fleets | sections absent | rows are built (men grouped by thousands, ships), but Mercator raises its start armies in the first-day setup, after the start screen, so day zero has none | simulation / day zero |
| Outliner estates | £icons with loyalty / influence / land | absent | ESTATE_OL_ENTRY with the estates view's colours; Mercator now draws EU4 "£name" text icons (GFX_text_<name>) inline in any bitmap-font text | layout |
| Outliner row text | names end at x 3413 | 3416 | 2-3 px further right (the orange left edge is drawn by both; rows look darker in EU4 only because a different map shows through their 80% backdrop) | layout |
| Map mode slots | 10: diplomatic, political (active), trade, dynasty, religion / coalition, empire, culture, institutions, trade goods | 6 (terrain, political, trade, religion, region, culture) + 4 empty | EU4's ten defaults, GFX_mapmode_<mode>; dynasty, coalition, empire and institutions have no Mercator map mode, so their slots do nothing | layout; map modes |
| Minimap panel buttons | 4 blue category buttons, 6-button bar (menu, ledger, history, modifiers, goto, hotkeys), round log button | ledger and menu only, empty slots | all of minimappanel.gui drawn; history, modifiers, goto, hotkeys, log and categories have no action yet | layout |
| Minimap panel position | anchored at the screen corner | 5 px left, 4 px up (shifted so the frame art met the edges) | corner-anchored; every part aligns at 0,0 | layout |
| Mouse cursor | gfx/cursors/normal.cur | Windows arrow | normal.cur through the mod overlay; EU4's other cursors (selected, select_hint, move, build) are not used yet | layout |

The value rows are what EU4 shows after its setup; Mercator's start screen shows the state before its first-day setup
(start bookings, merchants), so they belong to day-zero simulation work.

## Country window

`compare_court.png` (Mercator `merc3440/37_court.png`).

Fixed:

- The top bar's flag now opens Court, as in EU4.
- The window now sits where EU4 puts its country views: (0, 140), with the background at (-7, -10)
  (countrycourtview.gui). Its rows now line up with EU4's to within 3 px.
- The court page is rebuilt on countrycourtview.gui's positions. EU4's borderSize 4 on its text boxes is modelled
  as 4 px padding and a box tall enough that the text starts 4 px down.
- Ruler, heir and consort lines follow FUN_140ed2be0:
  - the ruler is the government_names title, a space and the name;
  - the heir and consort are their title, ": " and the name;
  - the title is the first government_names entry whose trigger holds, by rank, and the heir and consort lists are now
    imported;
  - each line has its gender icon;
  - ages use HEIR_AGE;
  - the consort has a skills row;
  - without an heir or consort the line reads NO_HEIR / NO_QUEEN.
- The heir's claim follows FUN_140a524e0: HEIR_CLAIM with CLAIM_WEAK, CLAIM_AVERAGE or CLAIM_STRONG, split at
  CLAIM_STRENGTH_WEAK_THRESHOLD and CLAIM_STRENGTH_AVERAGE_THRESHOLD, then " (claim to two decimals)" in the same colour.
  The crown shows from AGE_OF_ADULTHOOD.
- The heir button follows FUN_140ed1ad0: disinherit with Leviathan in a non-elective monarchy with heirs; support heir
  in an elective one.
- Advisor rows follow FUN_140ecd760:
  - each row has a portrait frame, religion and culture rings, the advisor's name (or NO_ADVISOR), skill and salary
    (COUVIEW_MCOST);
  - on the right: the monthly gain in a large number (§W, or §R below zero), a bar of power against the most power that
    can be held (POWER_MAX), and CV_COURT_POWER.
- Advisor slots open EU4's Select Advisor overlay (court_select) with the hiring list and a Back button. The list
  holds every category; EU4 filters it by the slot clicked.
- Mercator's text renderer now draws EU4's inline colour codes ("Age: §Y41§!") in their colours.

Remaining:

| Item | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Personality icons (ruler 3 slots, heir, consort) | shown | missing: the icon comes from FUN_1408efc40, not traced; day-zero personalities are rolled monthly in Mercator | layout; simulation |
| Heir claim | 95.42 | 95.00 (the history value) | simulation |
| National focus | Diplomatic (checked) | none at the start | simulation / day zero |
| Monthly gain, power | 6 / 7 / 6, 84 / 98 / 84 | 7 / 5 / 7, 98 / 70 / 98 | follows from the focus and the top bar's power gap |
| Abdicate and disinherit buttons | enabled | dimmed: not simulated | simulation |
| Advisor "active for" age | shown with an advisor | missing | layout |
| Window header | Court title 2-3 px lower | | layout |

### Country window heights (3440x1440)

Government, Diplomacy, Trade, Decisions, Stability, Religion and Estates were drawn at their 590 px standard height;
EU4 draws them 928 px tall on this screen. Mercator's gui parser now reads EU4's `if_resolution` blocks (position, size
and sprite for a range of screen heights), and these tabs use them:

- Backgrounds take their `_large` / `_huge` sprites. Religion and Decisions choose them in their gui; the other five in
  code from `<view>_scaling_large/huge_min_inc` (900 and 1080 px tall).
- Lists follow EU4's sizes: the culture lists 100 px plus gov_view_scaling's +152 / +330 (FUN_140f34fd0); religion provinces 120 / 270 / 450;
  trade nodes 120 px plus the code's +150 / +302 (FUN_14101f7a0), 14 rows here as in EU4; estates 300 / 150 px plus
  +300 / +500 (FUN_140f27b20).
- Government culture lists: Francien 54% with a gold star, Occitan 35% and Gascon 10% with silver stars, as in EU4; rows
  30 px apart (28 px slot, 2 px spacing). The header reads "Francien (French)" (FUN_140f37b30) and the footer
  "Promoted Cultures: 2/2" (FUN_140f35910; the maximum from FUN_1402faaf0: num_accepted_cultures, base_values 2).

Remaining on these tabs:

| Item | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Diplomacy country list (search, filters, Name / Opinion) | shown | missing | layout |
| Diplomacy relations list height | grows in code (FUN_140ef97c0, countrydiploview inc) | 190 px; the code path is not traced | layout |
| Religion province list | provinces without the state religion ("All of your provinces already have the state religion") | every province | layout |
| Religion "Include Subjects", Stability "Show Subject Revolts" | shown at the bottom | missing | layout |
| Culture row names | 2 px further right | | layout |
| Change Government button | enabled (red) | enabled (red); clicking only explains it is not simulated | done |
| Government header | crown icon (government_type_icon) and "Kingdom" | same (rank name FUN_140317a60, icon frame FUN_1407ad070) | done |
| Strengthen Government button, absolutism "?" boxes | disabled button, grey icons, white "?" | same | done |
| Reform row "French Feudalism" and the summary text block | not on this page | removed | done |
| Country Modifiers header and button, demote buttons enabled, footer and header heights | as EU4 | same | done |
| Window title weight | thin vic_29s | heavier (shadow) | layout |
| Promote / demote culture buttons | enabled | dimmed: not simulated | simulation |
| Tab titles | "Decisions and Policies", "Stability and Expansion" | "Decisions", "Stability" | layout |

### Court tab (3440x1440)

Matches EU4: ruler personalities as their first modifier's ideas_EU4 icon (FUN_140ed0400 / FUN_1408efc40), the
ruler's empty-slot pie (reign years against FIRST_EXTRA_PERSONALITY + YEARS_PER_EXTRA_PERSONALITY), Abdicate and
Disinherit drawn enabled.

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| National focus | DIP (save national_focus=DIP): 6/7/6 a month | none: 7/5/7 | simulation |
| Monarch power at the start | 84/98/84 (save powers) | 98/70/98 | simulation |
| Heir claim | 95.424 (save) | 95.00 | simulation |
| Heir and consort personalities on day zero | intricate web weaver; zealot | none until the first monthly roll | simulation |
| National focus check mark on the focus button | shown on DIP | not shown | layout (needs the focus) |

### Diplomacy tab, opinion list (3440x1440)

Matches EU4: the countries listed (those with a province the player has discovered, FUN_140efc090), their order by
name, the two columns (their opinion of us, ours of them, FUN_140ef3d70), the colours, the list height for the screen
(countrydiploview_scaling_*), the selected Opinions tab button and the scrollbar.

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| France and Aragon | +21 / +23 | +7 / -141 | simulation (opinion modifiers) |
| France and its subjects (Armagnac, Auvergne, ...) | +75 / +75 | 0 / 0 | simulation (subject opinion not ported) |
| Search box and the five filters | work | drawn only | UI |

### Economy tab (3440x1440, UI at 1:1)

Matches EU4: row positions (text 4 px down for borderSize 4), the number colours (FUN_1414bd200: yellow 0.00, green
income, red expense, signed green balance), the grey modifier column "(2.0%)" in vic_18_grey's own grey (166), the
loan amount "128" in yellow with the coin icon (TAKE_LOAN_SUM), inflation "0.00%", war exhaustion "0.0/20", the
inflation arrow (stable), and the six action buttons (repay buttons greyed with no loan).

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Taxation | 8.67 | 9.04 | simulation |
| Vassals income | 3.09 (35.0%) | - | simulation (vassal income not ported) |
| Army maintenance | 7.82 | 0.00 | simulation |
| Fleet maintenance | 1.44 | 0.00 | simulation |
| Fort maintenance | 4.00 | 3.50 | simulation |
| Taxation modifier (global_tax_modifier) | (5.0%) | (10.0%) | simulation: a +5% source too many; it explains most of the 9.04 vs 8.67 tax |
| Trade income | 2.70 | 2.35 | simulation |
| Rows not simulated (gold, harbor fees, subsidies, ...) | 0.00 | - | kept: the simulation does not compute them |
| Knowledge Sharing income row | shown | missing | UI (DLC row) |
| Inflation arrow | yearly change | always stable | simulation (yearly inflation change not modelled) |

### Trade tab (3440x1440, UI at 1:1)

Matches EU4: the stats panel (icons and their scale, labels, signed and coloured values: FUN_1414bbe90, FUN_1414be1a0,
FUN_1414bca50), the trade income pie (OTHER black then TRADE green from 6 o'clock, colours from eu4.exe), the income
figure with its coin, the embargo and transfer headers, Promote Mercantilism greyed, the sort headers, and the node rows
(leading trader's shield, merchant icon, collect / transfer indicator, income, total power, our power, value in
FUN_14101d300's three figures, Send / Change), in EU4's order by our trade power. Text and coins are placed to the pixel.

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Trade income (header) | 5.40 | 2.36 | simulation (EU4 reads country +0x778; the economy tab shows 2.70) |
| Trade steering / global trade power / privateer efficiency | +2.6% / +4.7% / +0.6% | +5.3% / +1.3% / +1.3% | simulation (modifier sources) |
| Embargo efficiency | +10.0% | +0.0% | simulation (source not found) |
| France's merchants at the start | Bordeaux (steering), Valencia (collecting) | Champagne (collecting) | simulation (start merchants) |
| Tunis, Sevilla: transferring toward Champagne | green arrow, income shown | blue arrow, no income | simulation (pull reachability) |
| Champagne total power / value | 531 / 8.37 | 742 / 11.8 | simulation (node power and value) |
| Nodes listed | also Constantinople, Ragusa, ... (more than fit; scrollbar) | 14 (no scrollbar) | UI: EU4's list is the country's node presence list (country +0x1480), not traced |
| Income for power with no collection or transfer (indicator 3) | FUN_140b5fd20 | blank | UI (not traced) |
| Sort headers | sort | drawn only | UI |

### Technology tab (3440x1440, UI at 1:1)

Matches EU4: text inset and top-aligned as EU4's borderSize places it (new mercator_valign = "top"), the time value
(FUN_141009350: cost modifiers + institution penalty + TECH_AHEAD_OF_TIME per year the *current* level is ahead, which
FUN_140b6e820 reads; 0% for France at the start), the required institution icon (green when embraced), the research
button greyed while the power is short of the cost, the progress bar (power over cost), innovativeness 0.0 and the
plain red bar (the institution icons moved behind the book button, as EU4 keeps them in institutions_window).

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Research items (temple, marketplace and trade range, ...) under the next level | icons | empty | UI (FUN_141009b10 not traced) |
| Progress bars (power over cost) | about 10% each | adm and dip nearly empty | simulation (monarch power at the start) |
| Institutions window (overlay, spread, embrace cost) | its own window | icons toggled in the bar | UI |
| Innovativeness | grows | 0.0 always | simulation |

### Ideas tab (3440x1440, UI at 1:1)

Matches EU4: the shield at unique_ideas_category (15, 130) + (7, 10), the title and tradition values inset by
borderSize 4 in EU4's 32 px boxes, tradition icons at scale 0.5 (32 px), tradition values coloured as modifiers
(FUN_1414bbe90: green), the seven national ideas greyed while not taken (gfx/FX/buttonstate.shader PixelShaderDisable,
Rec. 709 luma, now used for every disabled widget) and the slot text from the top of countryideaview_ideagroupunlockitem.

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| First idea slot | blue tint and gold rim | plain | most likely EU4's hint highlight (hint_tag "hint_ideagroup"); FUN_140fa4850 shows available_idea_glow by unlock level, not for this locked slot |
| National idea progress | grows with idea groups | never taken | simulation |

### Missions tab (3440x1440, UI at 1:1)

Matches EU4: missions placed by countrymissionsview.cpp's per-column next free row (FUN_140fc3c90; two at position 3
fill rows 3 and 4), arrows by FUN_140fc32b0 (arrow_half_top and skip_tier only within a column; a branch-out sprite
alone for another column), greyed until the parent mission is complete (buttonstate's disable shader: 175/137/90/44
exactly as captured), [Root.X] titles from customizable_localization when no trigger precedes an untriggered text
("Branching Mission"), mission_title maxWidth 90 drawn from the top, the smoothListbox scrollbar on the list's right
edge, and the country row (the viewed country highlighted, then its subjects in tag order).

| Gap | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Mission completion | arrows and icons turn gold | never complete | simulation |
| Subject shields | open that subject's mission tree | tooltip only | UI |
| Skip-tier through a cell holding a mission | not drawn there | drawn | UI (only when a column has a mission between parent and child) |


### Decisions tab (05_country_tab_8)

Matched: title HEADER_DECISIONS, policy capacity (FUN_140959a80: BASE_POSSIBLE_POLICIES + possible_policy +
possible_<cat>_policy, green while below it) and cost (§Y0§! for zero, FUN_1414be9f0), capacity icons at scale 0.6,
free slot then empty slots, header labels and the six French decisions in alphabetical order, with banners tinted
NGui DECISION_COLOR (a decision's own `color` wins; major ones MAJOR_DECISION_COLOR). EU4 centres text in maxWidth after
borderSize, so centred boxes here are maxWidth + 2 x border wide.

| Item | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Active policies | none at start; chosen in play | none, cannot be chosen | simulation |
| Policy bonuses list | empty at start | empty | none |
| List height at other resolutions | decisions_listbox grows (large +144, huge +314) | fixed at the 1440 height | UI |
| National/bonus headers | | 1 px left (rounding) | UI |


### Stability tab (05_country_tab_9)

Matched (same date, 11 November 1444): title HEADER_STABILITY_EXPANSION, every widget at countrystabilityview + (7, 10),
WAREX_PROGRESS, the trend arrow frames (FUN_140f87e80; thresholds -0.1 / 0.1 at DAT_141dc19ec / DAT_141dc1528), the
stability bars and the marker moving 16 px a point, the four disasters whose potential holds (FUN_140f86bd0), greyed
like EU4's, GOVCAP_PROGRESS_VALUE, STATES_INFO_TEXT / TERRITORIES_INFO_TEXT, unrest with two decimals, the rebels header,
break-country bar and the Show Subject Revolts checkbox. The shared window title was 4 px left on every tab (EU4 centres
in maxWidth after borderSize); fixed.

| Item | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Stability | 0 | 1 | simulation (start value) |
| National unrest | -2.00 | -5.00 | simulation (follows stability and modifiers) |
| Governing capacity | 198/400 | 199/500 | simulation (capacity 100 high, used 1 high) |
| War exhaustion trend | frame 2 (monthly change in [-0.1, 0)) | frame 3 (0) | simulation (the peace static modifier's war_exhaustion is not in the country's modifiers) |
| Rebel list | empty | empty | rebels are not simulated |
| Colonial growth | +25 | +25 (technology value; EU4 adds global_colonial_growth from every source) | UI |


### Religion tab (05_country_tab_10)

Matched (same date, 11 November 1444): every widget at countryreligionview + (7, 10); the state religion icon 62 px
right with no secondary religion or school (FUN_140fe7df0, + 0x3e); religion_modifiers_listbox rows (ideas_EU4 icon,
"name: value" in signed colours) inside its borderSize 10; tolerance colours (FUN_140fec140: red below -1, yellow below
2) and the heretic/heathen icons from the religion database order; the Catholic window (papal influence, reform desire,
conversion resistance); the Defender of the Faith tier frame and the 0.6-scale greyed emperor button (Emperor DLC,
flag 0x14233ff44, bit 0x8000 in FUN_140cc5ba0); unity, missionary strength (coloured, no "+"); the FULL_UNITY state
with its huge background, hiding the sort buttons; the Include Subjects / Autonomous row. Word wrap now breaks a line
that reaches the limit (vic_18 measures "...no longer have the" at exactly 482 = maxWidth 490 - 2 x 4, and EU4 wraps).

| Item | EU4 | Mercator | Kind |
| --- | --- | --- | --- |
| Tolerance own / heretic / heathen | 6.0 / -1.0 / -2.0 | 4.0 / -2.0 / -3.0 | simulation (two points missing on each; likely a static modifier such as legitimacy's) |
| Papal influence | 0.32 | 0.00 | simulation (monthly papal influence gain not accrued) |
| Active cardinals | 1 cardinal portrait | none | simulation (the curia's cardinals are not modelled) |
| Papal controller shield | shown | none | simulation (the curia controller is not modelled) |
| Religious unity | 100% | 100% (taken as the state religion's share of development; FUN_1403b4780 not traced) | rule to trace |
### Military tab (05_country_tab_11)

Matches EU4: the Cradle of Civilization professionalism strip (background swap, +16 shift, markers from common/professionalism),
unit costs, power, fire/shock and ship cannons/hull, "Western Unit Tech", Army/Navy leader counts, the Rule Britannia doctrine
button, the stats formats and colours (FUN_140fafb40: traditions, morale, discipline, tactics against the exe's 0.5, combat width,
naval engagement from FUN_14032be50, cavalry ratio, ship durability, force limits as "used/limit"), the fort buttons, slacken and
maintenance checkbox, the leader rows (gender icon, "---", dismiss/detach from FUN_140fabbe0) and the recruit buttons' enabled state.

Differences left, all from the simulation or the capture state:

| Item | EU4 | Mercator | Cause |
| --- | --- | --- | --- |
| Regiments / ships per type | 18 / 7 / 2 / 4 / 8 / 8 | 0 | The capture state has no armies in catalog.armies before the campaign starts |
| Force limits | 25/35, 14/16 | 0/35, 0/16 | Same: no regiments counted |
| Fort defense | +1.7% | +10.0% | Mercator gives France the `luck` static modifier (+10%); EU4 gives luck only to AI lucky nations, not the player. EU4's 1.7% is `power_projection` (0.1 x PP 17), which Mercator has at 0 on day zero |
| Siege ability | +0.6% | +5.6% | `luck` again (+5%); army tradition 13 x 0.05 = 0.6% matches |
| Navy tradition | 2.6 | 5.3 | Start navy tradition differs |
| Land / naval morale | 2.76 / 2.16 | 2.58 / 2.10 | Morale modifiers missing (probably power projection and luck as well) |
| Forts | 4/4 | 5/5 | Fort count differs by one |

### Subjects tab (05_country_tab_12)

Matches EU4: the list background (the striped overlay only shows in the overlord view, FUN_140f50d20, so the column
dividers of GFX_country_subject_bg_huge show), the rows' text placement (EU4 text boxes span maxWidth + 2 x borderSize, text
from the top inset even when the line is taller than maxHeight), the subject income per row (two decimals cut towards
zero), the military focus icon (frame 1, no focus, for types that `uses_military_focus`), the income panel (vassal income
35.0% from `vassal_income`, colony 0%), and the currency sign drawn as GFX_icon_font_gold centred in the line, as EU4 does
for "\u00a4" in every font.

Differences left:

| Item | EU4 | Mercator | Cause |
| --- | --- | --- | --- |
| Opinion of France | +70 / +75 | - | preview_opinion_range leaves the subject relation's part undecided and returns nothing for a subject and its overlord |
| Liberty desire | 45% / 30% / 30% / 27% / 35% | - | preview_update_liberty_desire first runs on the monthly tick; EU4 has it at load. It also counts regiments, which this capture state does not have |
| Army size | 8 / 5 / 5 / 5 / 6 | 0 | No armies in the capture state |
| Auvergne income, total | 0.47, 3.09 | 0.46, 3.08 | Monthly tax differs slightly |
| Bonus column crown | a crown icon per row | none | Not found in subject_item's widgets; source not traced |

### Estates tab (05_country_tab_13)

Matches EU4: the estate rows' pitch and place (estate_items_gridbox at y -17 with 130 px slots), each estate's name
(custom_name, so France's burghers are the Bourgeoisie), loyalty and influence in EU4's colours (FUN_14071cab0 /
FUN_14071c7e0), the privilege count against ESTATE_PRIVILEGES_MAX_CONCURRENT plus slot modifiers, the privilege slots (held
privileges, then one empty slot; a held one is grey while it cannot be revoked, as the nobles' Strong Duchies are at 50
loyalty and 61 influence), the loyalty tier's country modifier scaled by influence (clergy +5.0% tax, nobles +20.0%
manpower recovery, burghers +5.0% trade efficiency; a faction's influence modifier stays hidden without the faction), the
land shares cut to whole percent (12 / 53 / 3 / 30), the land pie with its overlay, crown land "No Effect" at 30%, and
the three crown land interactions. Estate names and the rows' text are pixel-exact.

Differences left:

| Item | EU4 | Mercator | Cause |
| --- | --- | --- | --- |
| Scaled icons (land shares at 0.5, loyalty 1.2, influence 1.4, effects 0.5) | smoothed | sharper, edges differ by a pixel | Mercator's sprite scaling filters differently from EU4's texture sampling (all tabs) |
| Pie slices | soft edges | hard edges | Mercator's pie is drawn per pixel with 4x4 coverage, EU4's is a textured mesh |
| Crown land interaction buttons | enabled state from FUN_1404128b0 | always drawn enabled | The interactions' triggers are not checked for the button state yet |
| Agenda | (none at the start) | icon only when an agenda is active | agenda_effects and agenda_state are not drawn yet |
| France's estates | decided | estates_known is false | estate_nomadic_tribes' trigger reads has_country_modifier, which the start state cannot decide; the page no longer shows the note |
| Modifier colours | good/bad per modifier | positive green, negative red | Modifiers whose negative value is good (costs) would show red |

## Input

- EU4's province window tabs need the button held (a 60 ms SendInput press did nothing; a press held for one second worked).
  Its other buttons accepted 60 ms clicks.
- Mercator: a click two seconds after switching to fullscreen fell through to the map (`covered=0` in MERCATOR_UI_TRACE)
  and selected the sea zone under the window; three further tries three seconds after opening the window were claimed.
  The interface's hit areas follow its last paint, so a press before the next paint can reach the map.
