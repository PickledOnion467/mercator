# Installed campaign interface assets

Mercator resolves these sprites from the original EU4 installation used by the launcher. The local root for this build is D:\SteamLibrary\steamapps\common\Europa Universalis IV. Paths below are relative to that directory.

| Interface element | Source definition | Runtime image |
| --- | --- | --- |
| Upper-left resource frame | interface/topbar.gfx · GFX_topbar_bg | gfx/interface/topbar_UL.dds |
| Country banner | interface/topbar.gfx · GFX_topbar_banner | gfx/interface/topbar_banner.dds |
| Gilt shield surround | interface/topbar.gfx · GFX_topbar_big_frame | gfx/interface/topbar_big_frame.dds |
| Flag shape and metal rim | interface/general_stuff.gfx · the maskedShieldType each widget names (GFX_shield_small, _small_claim, _medium, _thin, _fancy) | that type's textureFile1 (overlay) and textureFile2 (mask) |
| Country flag | Imported country tag | gfx/flags/<TAG>.tga |
| Speed dial | interface/speed_controls.gui and interface/speed_controls.gfx · GFX_speed_indicator | gfx/interface/speed_indicator.dds |
| Center pause ribbon | interface/topbar.gfx · GFX_pause_banner | gfx/interface/pause_banner.dds |
| Domestic province window | interface/provinceview.gfx · GFX_provinceview_bg_new | gfx/interface/provinceview_bg_new.dds |
| Foreign province window | interface/provinceview.gfx · GFX_provinceview_foreign_bg_new | gfx/interface/provinceview_foreign_bg_new.dds |
| Province and region tabs | interface/provinceview.gfx · GFX_province_tab_button | gfx/interface/province_tab_button.dds |
| Buildings pane | interface/provinceview.gfx · GFX_provinceview_building_bg | gfx/interface/provinceview_building_bg.dds |
| Landscape illustration | interface/combat.gfx · GFX_combat_terrain_<terrain> | gfx/interface/combat_terrain_woods.dds and terrain-specific equivalents |
| Outliner | interface/outliner.gfx · GFX_outliner_top, GFX_outliner_standard, GFX_outliner_header, GFX_outliner_bottom | gfx/interface/outliner_top.dds, outliner_standard.dds, outliner_header.dds, outliner_bottom.dds |
| Minimap surround | interface/menubar.gfx · GFX_minimap_bg | gfx/interface/minimap_bg.dds |

The installed GFX sometimes uses a legacy .tga path whose available file is .dds. The compatibility resolver checks that replacement in the same directory. The landscape is selected by the province's imported terrain identifier. The captured London example uses combat_terrain_farmlands.dds. The wooded illustration in the supplied mockup has its matching art in combat_terrain_woods.dds.

The local 1444 snapshot supplies the values and records. The right-hand outliner displays imported diplomatic ties and historical leaders. The buildings pane shows a historical fort where the province has a fort record. Construction, treasury, standing armies, and live diplomatic tasks remain unavailable. The game images remain in the EU4 installation.
