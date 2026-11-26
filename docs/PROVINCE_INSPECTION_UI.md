# Province and owner inspection

Selecting a province in the campaign opens its information panel. The panel reads the original province identifier, current preview owner and controller, and the starting scenario's terrain, area, region, culture, religion, trade good, cores and claims. English names are resolved through the same directory and localization replacement layers used by the other preview data. Each distinct province label is stored once in the inspection catalog.

The development row uses the installed province tax, production and manpower sprites. The three values are available independently to both shipped layout variants. Sea zones, lakes and impassable provinces use the compact history layout. Province types determine which values the interface shows.

Inspect owner opens the selected province's owner profile and points the Government, Diplomacy, Economy and Military pages at that country. The player country and selected map province stay in place. Selecting a province again returns to province information. The owner or inspected country's flag is loaded through the mounted asset resolver.

## External layout bindings

The province bindings are province_id, province_tax, province_production, province_manpower, province_terrain, province_area, province_region, province_culture, province_religion, province_goods, province_cores and province_claims. inspector_history is the scrollable summary. inspector_flag is the flag of the province owner or the inspected country, and player_name keeps its separate meaning.

The conditions province_land and compact_history choose a profile layout. province_owner_available enables the inspect_owner action. inspector_flag_available shows a flag widget when its local texture is available. The window renders from the external GUI definition and the same widget runtime as the management pages.

The installed-map regression checks London as original province 236. It verifies 7 tax, 7 production and 6 manpower, plus Farmlands, Britain, English, Catholic, Cloth and an English core. The owner action opens England while the interactive campaign stays French. Both layout variants run these checks at the four tested viewport sizes.

The province and country information remains historical data. It does not implement development actions, building controls, recruitment, or live changes to cores and claims.
