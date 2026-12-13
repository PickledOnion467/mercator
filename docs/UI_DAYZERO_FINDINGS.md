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
| Pixel pass (2026-12-13) | | header names, Military/Trade labels and values, development numbers, Queue tab, fort picture, unit row, trade block 3-6 px off | at EU4's pixels: provincename / capitalname / region_name + the window's (34, 52); the labels on one column; the trade block at EU4 + (-8, 120); tradenode_button at button_type_1.dds's own 149 x 31 (a quadTextureSprite button with no size takes its texture's size); the ship button greyed in inland provinces (Paris). Open: mercenaries enabled in EU4 (Mercator has no hiring), queue 4 vs 0 and the other start values | layout |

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
| Alert icons below the flag | shown | missing (Mercator shows its diagnostic map buttons there) | traced, not drawn yet: France's day-zero alerts are alert_too_few_rivals (HIGH, red), alert_advisor_slot, alert_disputed_succession, can_estate_seize_land, can_estate_call_diet, can_estate_sell_land (LOW, green). FUN_140df20f0 registers each alert's id with its name (FUN_140df5500(id, name)); the id is the GFX_alerticons frame (42, 4, 15, 109, 110, 111 matched in 01_map_hud); the banner is alerts.txt's category icon (GFX_alerticon_banner / _med / _low); the row starts at alerticon_startposition (140, 78), 45 apart (alerts.gui). FUN_140e02260 builds each alert's tooltip (too few rivals: FUN_1403d22d0, the wanted rival count). The checks that raise each alert are not found yet: raising goes through FUN_140e0cf40 (per-alert state at id x 0xa8: +0x48 shown, +0x40/+0x41 suppressed) into FUN_140e06fb0, but FUN_140e0cf40 has no static caller (only its .pdata entry), so it is reached indirectly; FUN_140e075b0 handles only alert 13 itself | layout |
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
| Diplomacy relation rows, enemies, rivals | France: allies Provence; appanage icon with 5 subjects; CB on England; Scotland guaranteed; gives and has access, each with 5 shields; enemies England and one more; rivals: three empty rebel-flag shields. England: alliance Portugal, CB France, three enemies, three rivals | generic rows; icons scaled into 30 px; no enemies or rivals | rows in FUN_140f01fb0's order (allies, subjects one row per subject type's diplomacy_overlord_sprite, overlord's diplomacy_subject_sprite, royal marriages, casus belli, guaranteed, guaranteeing, access given and held with the subjects); icons at their own size 7 px left of the list; shields one pixel apart (shielditem 28, subjects' shieldprogressitem 32, at y -1 / 0); enemies_box from +0x2218 (who rivals the country), rivals_box from +0x2248, and on the player's own view NUM_POSSIBLE_RIVALS minus its rivals placeholder shields (REB flag, FUN_140efd450). Rows and rivals at 0,0. Open (state): the capture run's lobby calendar checks run observer days with no player, so the AI picks France's first rivals and the render shows 3 rivals and 4 enemies; EU4 shows enemies at day zero, so its first rivals (FUN_1402eda50) are chosen before the first day, while Mercator's are chosen on the first day's alliance pass. Restoring the catalog after the lobby days is not possible by copy (the UI and map keep pointers into it). Overflowing rows' squeeze is not traced | layout, sim |

## Map modes (started 2026-12-13)

| Item | EU4 | Mercator | Notes |
| --- | --- | --- | --- |
| Map-mode slot 1 (GFX_mapmode_diplomatic) | MAPMODE_DIPLOMACY: provinces coloured by their owner's diplomatic relations towards the selected country, stripes where it has a core | drawn (fixed): new preview_map_mode::relations behind the button | Base colours found: FUN_1412f0b40 is eu4.exe's per-mode base colour switch (one case per map mode; it needs the decompiler's payload limit raised, ghidra_scripts/DecompileLong.java). Case 5: own provinces (0.1, 0.66, 0.1), occupied by the selected country (0.7, 1, 0.3), then the owner's relation: same war side dark green, subject either way teal (0.03, 0.76, 0.6), allied blue (0.035, 0.426, 0.91), at war red (0.7, 0, 0), royal marriage purple (0.4, 0.11, 0.58), guarantee (0.5, 0.1, 0.9), warning (1, 0.8, 0.3), federation, independence support, else 0.5 grey; relation list offsets identified through FUN_140a752b0 and FUN_14036a8e0 (world_preview_win.cpp relations_color). The interface run writes interface-3440x1440-mapmode-22.bmp; against mm_1_diplomatic the same provinces take each colour (France green, appanages teal, Provence's Anjou and Barrois blue, English Normandy and Guyenne striped with French cores). Remaining: camera tilt and overall brightness as in the other modes. Earlier notes: eu4.exe: FUN_140822580 names the modes (4 trade, 5 diplomacy, 6 military access, 7 opinion, 8 coalition, 0xb culture, 0x17 trade goods, 0x1d institutions, 0x21 dynasty ...); the per-province colour dispatcher is FUN_1412fdcb0 (its own numbering: case 5 calls the empire colours FUN_1412eea00, MAPMODE_EMPIRE_PROVINCE_FOR_*). Diplomacy stripes traced: FUN_1406ec450 maps mode 5 to stripe pass 6 of FUN_1412fdcb0, which per province (BGRA bytes) draws nothing unless the selected country is real; the selected country's own provinces: (25, 198, 198) when FUN_140a1b9d0 is non-null, else (25, 168, 25) when it has no core there (FUN_140098840) or FUN_140a284e0 holds, else nothing; other provinces where it has a core: DAT_141dc2500 (0.10, 0.66, 0.10) x 255; where it has a claim (province +0x4c0 list): DAT_141dc2510 (1.00, 0.78, 0.11) x 255. The base relation colours (own green, subjects teal, allies blue, others grey in mm_1_diplomatic) are not in FUN_1412fdcb0, FUN_14130fe30, FUN_1410a6130 or the constant block 141dc23f0-141dc25c0's other readers; not found yet |
| Map-mode slot 6 (GFX_mapmode_coalition) | MAPMODE_COALITION: the selected country blue, coalition members against it red, others by the AE / opinion gradient | drawn (fixed): new preview_map_mode::coalition | Case 8 of FUN_1412f0b40 (read from the disassembly, ghidra_scripts/ListFuncRange.java, as the decompiler drops the colour arguments): own (0, 0, 1); country +0x18f8 (coalition target) = selected (1, 0, 0); else AE opinion (FUN_140383db0) and opinion (+0x2380, clamped -200..200) blend the NGraphics AGGRESSIVE_EXPANSION_GREEN / AMBER / RED defines by min(-AE, AG_FOR_MAX_COLOR_IN_COALITION_MAPMODE) / that define, split at NDiplomacy.AE_COALITION_THRESHOLD; (0.5, 0.5, 0.5) at no AE (world_preview_win.cpp coalition_color). interface-3440x1440-mapmode-23.bmp against mm_6_coalition: France blue, all others grey, as in EU4; EU4's blue reads more violet under its lighting (the shared brightness finding). Stripe pass 0x1e (relation +0x45 bit 1) not identified |
| Map-mode slot 9 (GFX_mapmode_institutions) | Each owned province by its share of the appeared institutions it holds fully, red - yellow - green | drawn (fixed): new preview_map_mode::institutions | Case 0x1d of FUN_1412f0b40 with no institution picked: held (presence > 99999 thousandths, FUN_140a28630) / appeared (gamestate +0x22a0, FUN_140770fe0) in thousandths on FUN_141513bf0's ramp 141fd5538 (0.85, 0.2, 0.2) - 141fd55a8 (0.85, 0.85, 0.2) - 141fd5618 (0.2, 0.85, 0.2) (world_preview_win.cpp institutions_color). interface-3440x1440-mapmode-24.bmp against mm_9_institutions: the whole visible map green (feudalism held everywhere), wasteland grey, as in EU4. Not done: the picked-institution view (FUN_1408275a0) and the pass 0x18 stripes (latest institution still spreading in, FUN_140854740) |
| Slots 4, 6, 9 (dynasty, coalition, institutions) | modes | not drawn | the remaining EU4 modes behind the bar |
| Slot 7 (empire) | owner colours from FUN_1412eea00: Emperor (0.5, 0, 0.3), electors (0.6, 0.2, 0), free cities (0, 0, 0.6), other HRE provinces (0, 0.5, 0), elsewhere 0.5 grey; yellow (255, 216, 0) / orange (255, 100, 0) stripes from pass 5 of FUN_1412fdcb0 on HRE provinces whose owner fails FUN_1409e2d30 (capital outside the Empire) | the owner colours, from the NGraphics MAPMODE_EMPIRE_PROVINCE_FOR_* defines (interface-3440x1440-mapmode-21.bmp against mm_7_empire.png: the same provinces in each colour) | stripes drawn too (the same provinces striped yellow and orange as mm_7_empire); not modelled: the diet seat colour (MAPMODE_PERPETUAL_DIET_LOCATION, FUN_1409e2c80; no seat at the start) and FUN_1409e2d30's exception for the Emperor's overlord chain (+0xbe1) |
| Map-mode shading | every mode drawn like political: terrain lighting, relief, fog | fixed for the bar modes (religion, trade, trade goods, culture, empire): lit like political, with their own stripe layer (occupation only in political and terrain); Mercator's diagnostic modes stay flat | the whole map is still brighter than EU4's, as in political |
| Start camera | centred on Paris, zoom fitted at 8.336 (5 coast landmarks, RMS 8.4 px) | fixed: the capital at the measured zoom (was max(fit, 7)) | centring traced (FUN_141475db0, FUN_14139c6a0); the start height is measured, its source not traced. docs/NATIVE_REFERENCE_COMPARISONS.md "Start camera" |
| EU4 map-mode captures | D:/eu4_ui_runs/mm_1_diplomatic.png .. mm_10_tradegoods.png (3440x1440, France, 11 November 1444, start camera, after the Hundred Years' War event) | | taken 2026-12-13 07:17 by clicking the ten map-mode buttons in bar order (row 1 y 1244, row 2 y 1273, x 3192/3226/3260/3292/3327). An unrelated MediaInfoService.exe error box sits over the map centre (about x 1530-1925, y 650-800) and a "Tip" tooltip over the top bar, so compare outside those areas |
