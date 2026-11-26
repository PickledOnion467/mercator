# Campaign management pages

The campaign opens as a read-only view of the imported 11 November 1444 scenario. Government, Diplomacy, Economy, and Military are defined by controls in assets/eu4-preview/campaign.gui. The alternate layout moves those controls to a different position while preserving their actions. Their artwork uses locally installed country tab sprites through the mounted GFX index.

| Page | Historical source | Available in the campaign preview |
| --- | --- | --- |
| Government | Country history through the pinned SDK | Government type and rank when available, ruler, heir, dynasty, primary culture, state religion, and technology group |
| Diplomacy | Dated relations and war sides from the pinned SDK | Imported allies, subject and overlord ties, union partners, guarantees, and any wars returned for the bookmark |
| Economy | Owned land provinces in the loaded snapshot | Starting base tax, production, and manpower development totals |
| Military | Country leader definitions filtered to the bookmark | Named leaders defined on or before the bookmark whose recorded death date has not passed |

These pages describe the starting snapshot as the preview calendar advances. No economy, diplomacy, or military simulation is active. The pinned SDK's relation record has no subject subtype, so a dependency is presented as a subject or overlord tie. Wars are limited to the records recognized by the pinned parser. Treasury, income, recruitment, armies, and fleets are unavailable.

The inspector's scroll range expands to fit the text. Overflow shows a scroll indicator, and the mouse wheel scrolls the history independently of the world camera. Selecting a province takes the user back to province information. Escape closes an active management page first. Pressing Escape again returns to the country selection screen. Opening a page preserves the player country, map selection, and calendar state. The campaign date, pause control, and speed controls stay visible at the upper-right corner. The country-selection date controls keep their existing location.

## External layout

An actionable button opens a page by declaring mercator_action = "open_page" and mercator_argument = "government", "diplomacy", "economy", "military", or "inspector". The layout controls its location, dimensions, artwork, and key focus order. The same inspector_title, inspector_context, and inspector_history bindings display the active page. The country_flag binding displays the selected campaign country's flag when country_flag_available is true. The inspection_switch_available condition permits returning from management even when the map has no province selected.

The authorable tab style uses the sprite's frame and aspect ratio beside its label. Both layout fixtures use the same renderer, asset lookup, and data provider. The overall campaign composition follows Mercator's external layout. The selected local sprites correspond to the original named country tabs.

## Verification

The installed-map regression verifies that the French starting government retains Charles VII and his heir Louis, that diplomacy retains the Orléans dependency, that the Economy total matches imported province development, and that the Military page retains Jean de Dunois. Pointer input opens all four pages in each tested viewport of both layouts. The test checks map selection and paused state while switching, drives the Diplomacy list with mouse-wheel input, and captures the rendered pages at 3440×1440 and 1100×590.
