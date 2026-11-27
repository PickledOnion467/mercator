# Diplomacy view

In a campaign, right-clicking a country's land opens its diplomacy view, as in EU4. The tab opens the player's own.
Water and the interface ignore the right-click, and the map-mode chooser stays on F2, or on right-click where there is
no country. Escape returns to the inspector.

## Layout

`tools/gen_diplomacy_page.py` writes the page into `assets/eu4-preview/campaign.gui`. Every element sits at its position
in the installed `interface/countrydiplomacyview.gui`, offset by (+7, +10) into Mercator's page, and uses that file's
sprites:

- **Header.** The described country's shield, religion icon, name and government rank (with the rank strip), the
  ruler with skills, and the heir.
- **Opinion and reputation.** The three relation values.
- **Stats grid.** The 4 × 3 grid of cultures, stability, technology, policies, prestige, spies, ideas, revanchism,
  score and corruption, followed by the force limits and manpower.
- **Enemies and rivals.** Two rows of country shields.
- **Relations list.** EU4's rows, each a row sprite followed by shields.
- **Actions.** The actions, opinions and feedback buttons, and the action list: Declare War and the eight action
  categories.

## What the values are

The page shows start-date facts only. The rule is never to invent a simulated value.

| Element | Source |
| --- | --- |
| Name, religion, ruler and skills, heir | Country history at the start date. "(Interregnum)" without a ruler, "No Legal Heir" without an heir. |
| Rank | `government_rank` from history; unset is Kingdom. Duchies set rank 1 explicitly (Burgundy, Savoy, Milan, Austria, Brittany); kingdoms such as Scotland, Norway and Poland leave it unset. Monarchies show Duchy, Kingdom or Empire (`RANK_1` to `RANK_3`); other governments show their name. |
| Technology | The start technology level of the country's group. |
| Cultures | Accepted cultures, the primary included. |
| Policies, spies, ideas, revanchism, corruption | 0 at the start date by EU4's rules. |
| Opinions, reputation, stability, prestige, score, force limits, manpower | Need the simulation: shown as "-" with a tooltip saying so. |
| Enemies | Opponents in the start-date wars (`history/wars`). |
| Rivals | Chosen in play; none at the start. |
| Relations rows | `history/diplomacy` at the start date. |
| Actions | Shown, disabled with a tooltip; they need the simulation. Shown only for other countries. |

The relations rows follow EU4's order, each with its own installed sprite:

1. allies (`alliance`);
2. royal marriages (`royal_marriage`);
3. senior union partner and junior union partners (`union`: first is senior);
4. overlord, and subjects (`vassal` and `dependency`: first is overlord);
5. guaranteeing and guaranteed by (`guarantee`);
6. marches (`march`).

The installed interface test right-clicks England while playing France. It checks that the diplomacy view opens on
England while France stays the player, and captures it.

Open: EU4 chooses rank names through culture rules in `common/government_names`; Mercator uses the generic names. The
technology-group icon, the opinion and feedback panels, and the action sub-menus are not built.
