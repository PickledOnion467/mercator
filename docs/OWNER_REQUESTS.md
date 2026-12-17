# Owner requests

The owner's direct requests, in the order given, so none is lost. `[x]` done and verified in a test or capture,
`[~]` done but only partly verified or partly traced, `[ ]` open. Newest at the bottom.

## 2026-12-16

- [x] Diplomacy popups used the wrong shields (f0e6ccd)
- [x] Desktop shortcut to start Mercator (574cf12, tools/play-mercator.ps1)
- [ ] Military access mechanics (map mode done in 574cf12; passage rules, diplomatic actions, AI acceptance still open)
- [x] Remove the white capital dots from every map mode (574cf12)
- [x] Rivers enter the ocean as EU4's do (fade under the water)
- [ ] Lobby world view: unit counters everywhere when zoomed out, and political colours missing after changing the start date
- [~] Army/navy counters in the lobby: armies and navies are no longer shown before a country is played ("should not be loaded in the country select lobby")
- [x] Flag shadows off by default
- [x] Gold selection ring spins
- [x] Units walk facing the way they go
- [x] Order arrows for the selected army only, with the grow animation (rate traced: half a second)
- [~] Arrow fill shows the day-by-day progress ahead of the army; arrow starts at the army and updates per province
- [~] Smooth unit movement between provinces (the model walks to the new province at LAND_UNIT_MOVEMENT_SPEED)
- [x] Escape only works menus in a campaign, never leaves the country
- [x] Escape closes the army window before opening the menu
- [x] Province names sit under the models
- [x] Right-clicking water does not open the map mode list
- [~] Lines across the map while panning (trade route and label wrap at the map seam fixed; not reproduced in a capture)
- [x] Province click sound (player_province / click_enemyprovince)
- [x] Move order sound was Vic2's old one (sound/*.asset: a repeated `file` keeps the last)
- [x] Alerts open their screens when clicked (all alerts, per FUN_140e01070)
- [x] Trees only in the terrain map mode
- [~] Idle animations choppy (baked poses now blend into the next one)
- [x] Clicking off an army clears its ring
- [x] Dynasty map mode names dynasties, spanning bordering countries of one dynasty
- [x] Diplomacy map mode follows the clicked nation (its cores, claims and relations)
- [~] Great projects: investigate, then make them work (vanilla and mods, all from common/great_projects and defines)
  - [x] The whole definition read from the files (every vanilla and mod project): tiers' costs, months, province / area /
        region / country / conditional modifiers, triggers, on_upgraded
  - [x] Area and region modifiers for the owner's provinces there; conditional modifiers (traced: FUN_14095dff0)
  - [x] Upgrading: price and months with the upgrade modifiers, can_upgrade_trigger, tier rises, on_upgraded runs
  - [x] add_great_project_tier effect (Chinese missions)
  - [x] Synthetic mod project test (mercator_sim_overrides)
  - [x] Province window monument panel: every project in the province, picture, tiers, upgrade and money / manpower
        boost buttons with EU4's tooltips, progress bar (upgrades now run in days, as eu4.exe dates them)
  - [x] Cancelling an upgrade: full refund up to NEconomy.REGAIN_COST_BEFORE_PROGRESS of progress, half after
  - [ ] Boost and cancel confirmation dialogs, overlords upgrading in subjects
  - [x] Great projects map mode (case 70: green 0.5 + sum of tier + 1 over the province's projects / 10, else grey)
  - [ ] Building and moving projects (canals, moving monuments); AI upgrades
  - [ ] Upgrades under way are not kept in saves yet (nor are building constructions)
- [ ] Tiny trade ships face backwards and sit off the route line
- [~] Armies fade when zoomed out: traced, EU4 removes unit counters past map-icon depth 0.995 (about 800 units from the eye; FUN_14132e300), models stay
- [~] No toothed border on occupied provinces (border7 kind off; edges keep their ordinary kind)
- [~] Rebel-held provinces show occupation stripes (REB colour 30 30 30; test added)
- [~] Navies sail backwards (half turn now applied to ships as to land units)
- [~] Arrow centre fill glides through each day (clock share of the day) instead of jumping daily
- [x] Main menu on launch showed the whole flat political map: the menu opened before the loading's fit, which replaced
      its camera. It now opens after it, on EU4's NFrontend camera over Europe in the terrain mode (checked with a hidden launch capture)
- [ ] Diplomacy screen does not show a country's wars although it is at war (Ottomans, July 1446)
- [~] Starting truces: 33 of EU4's 54 (England1444_11_13) from history wars (leaving a war gives a truce with the other side,
      TRUCE_YEARS); the other 21, all dated the start day, have no history war and their source is not found yet
- [ ] The green Declare War button is never used in EU4 (diplomacy panel)
- [x] When at war with the country, the Declare War button becomes Sue for Peace
- [x] The player's war icons (enemy shield, war score %, war enthusiasm) at the bottom right (menubar.gui, FUN_1408137c0);
      the click opens the war overview
- [x] Declare War screen before declaring: casus belli list (and No Casus Belli), its description, enemy allies and
      call allies lists with land force totals, Cancel / Declare War. Still to do: the aggressive expansion line, per-ally
      call checkboxes and favour costs, the colonial war toggle
- [x] War overview window (from the war icon): name and start year, war goal, both sides' participants with their columns,
      land and naval forces, war-score bar, losses, Close, the peace button. Still to do: the battles list (no battle
      history is kept yet), participation, sorting, ticking war score, war goal progress bar
- [x] Parliament window (England): Start Debate, seats list (Kent, London, Oxford, Lancashire, Bedfordshire), Reset / Close
      (done: seats, issues, debates, chances, Close; not yet: bribes, Reset, the next-debate cooldown)
- [ ] Government reform view as in EU4 (owner screenshot, England): Kingdom header, Reforms available, Next Reform Tier date,
      0/100 bar, tiers with reform pictures and Locked rows, Back; the top-right button opens the parliament window
- [x] Fleet counters on the map as in EU4 (owner screenshot: green bar with the ship count, the flag at its end, the ship model behind):
      mapicons.gui navy_mapicon, the morale bar on the left and the pennant flag on the right
- [x] Ships in port, not on land ("the ships are rendering on the land rather than being in port"): every coastal
      province docks its fleets at positions.txt's port point (London's had been dropped by a pixel test)
- [x] Declare War dialog drawn under the diplomacy action buttons ("its in thewrong spot"): list rows now paint in
      document order, so the dialog covers the action list as in EU4 (asked whether a different place was meant)
- [x] Army shields cut off ("same with army shields"): fort map icons now draw under the unit counters
- [x] Reform view not centred on the government tab: x from EU4's gui offsets (-1)
- [x] Reform view should move up to block the page under it: y 88, to the Government banner
- [ ] Reform view "match this EXACTLY" (owner screenshot, England 1455): crown icon, 0-padded date, integer 0/100, every
      option per tier with the taken one framed, EU4's 110/180/260/340 entry heights, Locked / "You cannot select any of
      these." while reform progress is under the expand-administration cost, the taken reform's modifier grid, scrollbar.
      Built and matched by capture (tier counts 3/7/6/5 with the owner's enabled DLC set; Mercator's default enables every
      installed DLC, adding House of Lords and Exile Colonial Companies). Uncommitted: the suite is paused with the owner's
      "pause all vram intensive activities".
