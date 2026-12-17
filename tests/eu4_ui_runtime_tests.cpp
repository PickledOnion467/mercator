#include "eu4_ui_parse.hpp"
#include "eu4_preview_history.hpp"
#include "eu4_preview_definitions.hpp"
#include "eu4_preview_graphics_settings.hpp"
#include "gui_bitmap_font.hpp"
#include "gui_text_bindings.hpp"
#include <iostream>
#include <sstream>

using namespace extension;
using namespace mercator::eu4;

static void expect(bool passed, char const* message) {
	if(!passed) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
	try {
		expect(argc == 2, "Expected synthetic fixture directory");
		const std::filesystem::path root(argv[1]);
		const auto base = root / "base";
		const auto overlay = root / "overlay";
		const auto load_layout = [](DataFiles const& files) {
			return parse_preview_ui(read_ui_script(files.resolve("interface/mercator_campaign.gui")));
		};
		const DataFiles vanilla(base);
		const DataFiles layered(base, {read_mounted_mod(overlay / "descriptor.mod", overlay)});
		const auto original = load_layout(vanilla), replacement = load_layout(layered);
		const auto toolbar = original.find(0, "mercator_campaign");
		const auto other = replacement.find(0, "mercator_campaign");
		expect(toolbar && other && original.source != replacement.source, "External mod layout did not override the base file");
		const auto viewport = ui::layout_rect{0, 0, 828, 1066};
		const auto measure = [](preview_ui_document const& document, uint32_t root_id) {
			return [&document, root_id](size_t i, ui::layout_item) {
				auto const& widget = document.widgets[i];
				return ui::widget_metrics{widget.width ? widget.width : 20, widget.height ? widget.height : 20,
					widget.parent != root_id && document.widgets[widget.parent].kind == preview_widget_kind::list ? 20 : 0,
					widget.condition != "hidden"};
			};
		};
		std::vector<ui::layout_item> positions, alternative;
		const auto mount = [&](preview_ui_document const& doc, uint32_t node, auto& into) {
			auto const& root_widget = doc.widgets[node];
			const auto placed = ui::place_widget(root_widget, {viewport, viewport}, 2.f, root_widget.width, root_widget.height);
			ui::layout_subtree(std::span<const preview_widget>(doc.widgets), node, placed, 2.f, into, measure(doc, node));
		};
		mount(original, toolbar, positions);
		mount(replacement, other, alternative);
		const auto start = original.find(toolbar, "title"), changed = replacement.find(other, "title");
		expect(start && changed && positions[start - toolbar].bounds != alternative[changed - other].bounds,
			"External layout did not change the rendered coordinates");
		expect(replacement.widgets[changed].binding == "inspector_title" && replacement.widgets[changed].font == "Custom18",
			"Data binding or font not parsed");
		const auto list = original.find(toolbar, "list");
		const auto item = original.find(list, "row");
		expect(list && item && positions[item - toolbar].bounds.top == positions[list - toolbar].bounds.top - 20 &&
			positions[item - toolbar].clip.top == positions[list - toolbar].bounds.top,
			"List scrolled outside its own viewport");
		const auto hidden = original.find(toolbar, "hidden_card");
		const auto hidden_child = original.find(hidden, "label");
		expect(!positions[hidden_child - toolbar].visible, "Child visibility ignored the parent");
		{
			// Graphics settings: EU4's `shadows=yes/no`, default off (the owner's choice, 2026-12-16), a run's
			// MERCATOR_MODEL_SHADOWS override, a round trip.
			std::istringstream none(""), on("# comment\nfoo = bar\nshadows = yes\r\n"), off("shadows = no\n"), bad("shadows=maybe\n");
			expect(!preview_read_graphics_settings(none).shadows && !preview_read_graphics_settings(bad).shadows &&
				preview_read_graphics_settings(on).shadows && !preview_read_graphics_settings(off).shadows, "Shadows setting not read");
			preview_graphics_settings run; run.shadows = false;
			preview_apply_graphics_override(run, "1");
			expect(run.shadows && run.overridden, "MERCATOR_MODEL_SHADOWS=1 did not override");
			preview_graphics_settings kept; kept.shadows = false;
			preview_apply_graphics_override(kept, nullptr);
			preview_apply_graphics_override(kept, "x");
			expect(!kept.shadows && !kept.overridden, "An absent or unknown override changed the setting");
			const auto file = std::filesystem::temp_directory_path() / "mercator_settings_test.txt";
			preview_graphics_settings saved; saved.shadows = false;
			saved.messages["MILALLACCEPT"] = {true, false, false, true, false};
			expect(preview_write_graphics_settings(file, saved) && !preview_read_graphics_settings(file).shadows, "Settings did not round-trip");
			const auto messages = preview_read_graphics_settings(file).messages;
			expect(messages.size() == 1 && messages.at("MILALLACCEPT") == std::array<bool, 5>{true, false, false, true, false}, "Message settings did not round-trip");
			std::istringstream broken("message.X=yes,maybe,no,no,no\nmessage.=yes,no,no,no,no\n");
			expect(preview_read_graphics_settings(broken).messages.empty(), "A malformed message setting was read");
			std::filesystem::remove(file);
			expect(!preview_read_graphics_settings(file).shadows, "A missing settings file did not keep the default (off)");
		}
		{
			// Button sounds: sound/*.asset names (a mod's file replacing the game's file of that name), no paths outside
			// sound/, and a widget's clicksound, no_clicksound and mercator_default_clicksound.
			std::unordered_map<std::string, preview_sound> base_sounds, mod_sounds; std::vector<std::string> sound_notes;
			read_preview_sounds(vanilla, base_sounds, sound_notes);
			read_preview_sounds(layered, mod_sounds, sound_notes);
			expect(base_sounds.size() == 2 && base_sounds.at("click").path.filename() == "general_button_click.wav" &&
				base_sounds.at("click").volume == 1.0 && base_sounds.at("ok_click").volume == 0.5 &&
				!base_sounds.contains("escape"), "Sound assets not read");
			expect(mod_sounds.at("click").path.filename() == "modded_click.wav" && mod_sounds.at("click").volume == 0.25 &&
				!mod_sounds.contains("ok_click"), "A mod's sound file did not replace the game's file of the same name");
			const auto gui = parse_preview_ui(script::parse("guiTypes = { windowType = { name = \"w\" mercator_default_clicksound = \"click\" "
				"guiButtonType = { name = \"a\" clicksound = ok_click } guiButtonType = { name = \"b\" no_clicksound = yes } } }", "sounds.gui"));
			const auto w = gui.find(0, "w");
			const auto a = gui.find(w, "a"), b = gui.find(w, "b");
			expect(w && a && b && gui.widgets[w].default_clicksound == "click" && gui.widgets[a].clicksound == "ok_click" &&
				!gui.widgets[a].no_clicksound && gui.widgets[b].no_clicksound, "Button sound fields not parsed");
		}
		const auto base_art = read_ui_script(vanilla.resolve("interface/synthetic.gfx"));
		const auto overlay_art = read_ui_script(layered.resolve("interface/synthetic.gfx"));
		expect(base_art.source != overlay_art.source && overlay_art.scalar(2, "texturefile") == "gfx/interface/replacement.tga" &&
			overlay_art.scalar(2, "noOfFrames") == "3", "GFX override did not resolve from the same layer");
		{
			// Country shields come from maskedShieldType definitions, a mod's replacing the game's (slashes normalised).
			const auto shield_in = [](script::Document const& gfx) {
				for(uint32_t i = 1; i < gfx.nodes.size(); ++i)
					if(preview_ui_fold(gfx.nodes[i].key) == "maskedshieldtype") return preview_read_masked_shield(gfx, i);
				return std::pair<std::string, preview_masked_shield>{};
			};
			const auto base_shield = shield_in(base_art), mod_shield = shield_in(overlay_art);
			expect(base_shield.first == "GFX_shield_small" && mod_shield.first == "GFX_shield_small" &&
				base_shield.second.overlay == "gfx/interface/small_shield_overlay.dds" &&
				base_shield.second.mask == "gfx/interface/small_shield_mask.tga" &&
				mod_shield.second.overlay == "gfx/interface/mod_shield_overlay.dds" &&
				mod_shield.second.mask == "gfx/interface/mod_shield_mask.tga", "Masked shield definitions not read or not overridden by the mod");
		}
		expect(ui::horizontal_atlas(51, 3, 2) == ui::atlas_frame{34,17} &&
			ui::horizontal_atlas(51, 2, 1) == ui::atlas_frame{25,25} && ui::horizontal_atlas(649, 15, 14) == ui::atlas_frame{602,43} &&
			!ui::horizontal_atlas(51, 3, 3) && !ui::horizontal_atlas(2, 3, 0), "Atlas frame bounds are invalid");
		expect(ui::sliced_axis(0, 200, 96, 32, 32) == 0 &&
			ui::sliced_axis(31, 200, 96, 32, 32) == 31 &&
			ui::sliced_axis(100, 200, 96, 32, 32) == 48 &&
			ui::sliced_axis(199, 200, 96, 32, 32) == 95 &&
			ui::sliced_axis(1, 2, 96, 32, 32) == 48,
			"Scalable backdrop did not preserve corners or handle undersized targets");
		const auto decorated = parse_preview_ui(script::parse(
			"guiTypes = { windowType = { name = sample mercator_backdrop = frame mercator_style = surface } }"));
		expect(decorated.widgets[1].backdrop == "frame" && decorated.widgets[1].style == "surface",
			"External layout did not retain its skin declarations");
		const std::array buttons{ui::target_region<int>{{0,0,20,20},1}, ui::target_region<int>{{5,5,25,25},2},
			ui::target_region<int>{{5,5,25,25},3,false}};
		expect(ui::hit_test<int>(buttons, 6, 6) == 2 && ui::hit_test<int>(buttons, 6, 6, true) == 3,
			"Hit test did not respect clipping, order and disabled state");
		expect(ui::next_focus<int>(buttons, 1, false) == 2 && ui::next_focus<int>(buttons, 1, true) == 2 &&
			ui::scroll_origin(5, 11, 4, 8) == 7 && ui::scroll_origin(5, 11, 4, -8) == 0,
			"Keyboard navigation or list scroll bounds are incorrect");
		// Mercator layout extensions: subtree scale, viewport fitting, sprite regions, ink and padding.
		const auto styled = parse_preview_ui(script::parse(
			"guiTypes = { windowType = { name = host size = { x = 400 y = 300 } "
			"containerWindowType = { name = panel orientation = LOWER_LEFT position = { x = 10 y = -210 } size = { x = 200 y = 200 } "
			"mercator_scale = 0.5 mercator_fit = yes "
			"iconType = { name = art position = { x = 20 y = 40 } size = { x = 100 y = 60 } "
			"mercator_source = { x = 0 y = -14 } mercator_source_size = { x = 4096 y = 14 } } "
			"instantTextBoxType = { name = label size = { x = 80 y = 20 } mercator_color = \"246 232 196\" "
			"mercator_padding = { x = 3 y = 2 } mercator_shadow = yes mercator_text_size = 15 } } "
			"containerWindowType = { name = tall position = { x = 0 y = 0 } size = { x = 100 y = 1000 } mercator_fit = yes } } }"));
		const auto broken = parse_preview_ui(script::parse(
			"guiTypes = { iconType = { name = tip mercator_tooltip = \"one\\\\ntwo\" } }"));
		expect(broken.widgets[1].tooltip == "one\ntwo", "Authored tooltip line break did not become a new line");
		{
			// EU4's if_resolution (countrygovernmentview.gui's culture lists): each block's position, size and sprite apply
			// on screens min_height to max_height tall; outside every block the widget keeps its own.
			const auto tiered = parse_preview_ui(script::parse(
				"guiTypes = { listboxType = { name = list position = { x = 1 y = 2 } size = { x = 226 y = 102 } spriteType = GFX_a "
				"if_resolution = { max_height = 867 size = { x = 226 y = 102 } } "
				"if_resolution = { min_height = 868 max_height = 1051 size = { x = 226 y = 253 } position = { x = 5 y = 6 } } "
				"if_resolution = { min_height = 1052 spriteType = GFX_a_huge } } }"));
			const auto& list = tiered.widgets[tiered.find(0, "list")];
			const auto* small = preview_resolution(list, 768);
			const auto* large = preview_resolution(list, 900);
			const auto* huge = preview_resolution(list, 1440);
			expect(tiered.widgets.size() == 2 && list.resolutions.size() == 3, "if_resolution blocks were not kept on their widget");
			expect(small && small->size == std::pair{226, 102} && !small->position &&
				large && large->size == std::pair{226, 253} && large->position == std::pair{5, 6} &&
				huge && !huge->size && huge->sprite == "GFX_a_huge" && list.width == 226 && list.height == 102,
				"if_resolution picked the wrong block or overwrote the widget's own geometry");
			const auto plain = parse_preview_ui(script::parse("guiTypes = { iconType = { name = icon spriteType = GFX_a } }"));
			expect(!preview_resolution(plain.widgets[1], 1440), "A widget without if_resolution found a block");
		}
		const auto host = styled.find(0, "host"), panel = styled.find(host, "panel");
		const auto art = styled.find(panel, "art"), label = styled.find(panel, "label"), tall = styled.find(host, "tall");
		expect(styled.widgets[panel].subtree_scale == .5f && styled.widgets[panel].fit_parent && !styled.widgets[art].fit_parent,
			"Subtree scale or fit flag not parsed");
		expect(styled.widgets[art].source == ui::layout_rect{0, -14, 4096, 0},
			"Sprite source region not parsed with an edge-relative origin");
		expect(styled.widgets[label].color == std::optional<uint32_t>{246u | 232u << 8 | 196u << 16} &&
			styled.widgets[label].padding_x == 3 && styled.widgets[label].padding_y == 2 &&
			styled.widgets[label].shadow && styled.widgets[label].text_size == 15,
			"Text ink, padding, shadow or size not parsed");
		expect(!preview_ui_color("300 0 0") && !preview_ui_color("1 2") && !preview_ui_color("1 2 3 4") &&
			preview_ui_color("0, 0, 255") == std::optional<uint32_t>{255u << 16}, "Malformed colors were accepted");
		{
			const ui::layout_rect screen{0, 0, 400, 300};
			std::vector<ui::layout_item> placed;
			ui::layout_subtree(std::span<const preview_widget>(styled.widgets), host, ui::layout_item{screen, screen}, 2.f, placed,
				[&](size_t i, ui::layout_item) {
					auto const& w = styled.widgets[i];
					return ui::widget_metrics{w.width, w.height, 0, true};
				});
			// Panel: scale 2 * 0.5 = 1 per unit, anchored to the lower-left of the 400x300 host.
			expect(placed[panel - host].bounds == ui::layout_rect{10, 90, 210, 290} && placed[panel - host].scale == 1.f,
				"Subtree scale did not apply to the window");
			expect(placed[art - host].bounds == ui::layout_rect{30, 130, 130, 190} && placed[art - host].scale == 1.f,
				"Subtree scale did not reach descendant positions and sizes");
			// A 1000-unit window at scale 2 shrinks to the 300-pixel host height.
			expect(placed[tall - host].bounds.height() == 300 && placed[tall - host].bounds.width() == 30,
				"Fit-to-parent did not keep an oversized window inside its parent");
		}
		expect(ui::fitted_scale(1.5f, {0, 0, 590, 590}, 4, -458, 488, 454) < 1.5f &&
			ui::fitted_scale(1.f, {0, 0, 3440, 1440}, 4, -458, 488, 454) == 1.f,
			"Fitted scale must only ever shrink a window");
		// A fixed offset keeps its distance while only the window shrinks (a window below a HUD strip).
		expect(std::abs(ui::fitted_scale(1.f, {0, 0, 1100, 590}, 8, 150, 582, 600, 0, 20, true) - (590.f - 170.f) / 600.f) < 1e-4f &&
			ui::fitted_scale(1.f, {0, 0, 3440, 1440}, 8, 150, 582, 600, 0, 20, true) == 1.f,
			"Fixed-offset fitting scaled the offset or shrank a window that fits");
		// A fit margin keeps a lower-anchored window clear of a strip along the top of its parent.
		expect(ui::fitted_scale(1.f, {0, 0, 1100, 590}, 0, -730, 830, 730, 0, 96) == (590.f - 96.f) / 730.f &&
			ui::fitted_scale(1.f, {0, 0, 1920, 1080}, 0, -730, 830, 730, 0, 96) == 1.f &&
			ui::fitted_scale(1.5f, {0, 0, 3440, 1440}, 0, -730, 830, 730, 0, 96) == 1.5f,
			"Fit margin was not reserved, or shrank a window that already fits");
		{
			const auto responsive = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = host size = { x = 400 y = 300 } mercator_fit = yes "
				"mercator_fit_margin = { x = 0 y = 96 } mercator_fill = \"10 20 30 128\" "
				"containerWindowType = { name = pane mercator_min_viewport = { x = 1280 y = 0 } "
				"iconType = { name = slot size = { x = 48 y = 48 } mercator_sprite_binding = province_building_1 "
				"mercator_when = province_building_1 } } } }", "responsive-ui"));
			const auto host = responsive.find(0, "host"), pane = responsive.find(host, "pane"), slot = responsive.find(pane, "slot");
			expect(responsive.widgets[host].fit_margin_y == 96 && responsive.widgets[host].fit_margin_x == 0,
				"Fit margin not parsed");
			expect(responsive.widgets[host].fill == std::optional<uint32_t>{10u | 20u << 8 | 30u << 16} &&
				responsive.widgets[host].fill_alpha == 128, "Translucent panel fill not parsed");
			expect(responsive.widgets[pane].min_viewport_x == 1280 && responsive.widgets[pane].min_viewport_y == 0,
				"Responsive minimum viewport not parsed");
			expect(responsive.widgets[slot].sprite_binding == "province_building_1" && responsive.widgets[slot].sprite.empty(),
				"Data-named sprite binding not parsed");
			uint8_t alpha = 0;
			expect(preview_ui_color("1 2 3", &alpha) && alpha == 255 && preview_ui_color("1 2 3 4", &alpha) && alpha == 4 &&
				!preview_ui_color("1 2 3 256", &alpha), "Optional alpha component handled incorrectly");
		}
		{
			// Dated history replay: undated facts, then dated blocks up to the start date in order.
			const auto history = mercator::eu4::script::parse(
				"capital = \"Londinium\" fort_15th = yes center_of_trade = 1 seat_in_parliament = yes marketplace = no "
				"1300.1.1 = { capital = \"London\" center_of_trade = 2 } "
				"1444.11.11 = { marketplace = yes } 1444.11.12 = { fort_15th = no seat_in_parliament = no }", "history");
			const std::vector<std::string> buildings{"marketplace", "fort_15th", "temple"};
			const auto record = historical_province_record(history, 14441111, buildings);
			expect(record.capital == "London" && record.center_of_trade == 2 && record.parliament &&
				record.buildings == std::vector<std::string>{"marketplace", "fort_15th"},
				"Province history replay applied the wrong dated capital, trade centre, parliament or buildings");
			expect(historical_fort_level(history, 14441111) == 1 && historical_fort_level(history, 14441112) == 0,
				"Fort level ignored a later dated removal");
			// Permanent modifiers and the city flag come from effect blocks and scalars alike.
			const auto modified = mercator::eu4::script::parse(
				"is_city = yes add_permanent_province_modifier = { name = estuary duration = -1 } "
				"1400.1.1 = { add_permanent_province_modifier = { name = harbour duration = -1 } } "
				"1500.1.1 = { remove_province_modifier = estuary }", "modifiers");
			const auto with_modifiers = historical_province_record(modified, 14441111, buildings);
			expect(with_modifiers.city && with_modifiers.modifiers == std::vector<std::string>{"estuary", "harbour"} &&
				historical_province_record(modified, 15000101, buildings).modifiers == std::vector<std::string>{"harbour"},
				"Permanent province modifiers or the city flag were not replayed");
			// Event targets in province history, dated ones up to the start (Anbennar's holohana_target_* provinces).
			const auto targeted = mercator::eu4::script::parse(
				"save_global_event_target_as = forest_target 1444.1.1 = { save_event_target_as = dated_target } "
				"1500.1.1 = { save_global_event_target_as = later_target }", "targets");
			expect(historical_province_record(targeted, 14441111, buildings).event_targets == std::vector<std::string>{"forest_target", "dated_target"},
				"Province history event targets were not read up to the start date");
		}
		{
			// Installed rules: fort level and building slots derive from definitions, not from constants.
			preview_province_rules rules;
			read_preview_rules_document(mercator::eu4::script::parse(
				"fort_15th = { cost = 200 modifier = { fort_level = 2 } } courthouse = { modifier = { allowed_num_of_buildings = 1 } }",
				"buildings"), "common/buildings", rules);
			read_preview_rules_document(mercator::eu4::script::parse(
				"capital_city = { fort_level = 1 } city = { allowed_num_of_buildings = 2 } development = { allowed_num_of_buildings = 0.1 } "
				"base_values = { governing_capacity = 200 has_marines = yes }",
				"static"), "common/static_modifiers", rules);
			read_preview_rules_document(mercator::eu4::script::parse(
				"estuary = { province_trade_power_value = 10 picture = \"estuary_icon\" } bastion = { fort_level = 1 }",
				"events"), "common/event_modifiers", rules);
			read_preview_rules_document(mercator::eu4::script::parse("cloth = { base_price = 3 }", "prices"), "common/prices", rules);
			const auto fort = preview_fort_level(rules, {"fort_15th"}, {"estuary"}, true);
			expect(fort.buildings == 2 && fort.capital == 1 && fort.modifiers == 0 && fort.total() == 3 &&
				preview_fort_level(rules, {}, {"bastion"}, false).total() == 1,
				"Fort level did not sum building, capital and modifier contributions");
			const auto slots = preview_building_slot_count(rules, 20, true, {"fort_15th"}, {});
			expect(slots.allowed == preview_engine_base_building_slots + 2 + 2 && slots.next_development == 30 &&
				preview_building_slot_count(rules, 29, false, {"courthouse"}, {}).allowed == preview_engine_base_building_slots + 2 + 1 &&
				preview_building_slot_count(rules, 500, true, {}, {}).allowed == 12,
				"Building slots did not follow the city, per-development and building modifiers");
			expect(rules.event_modifiers.at("estuary").picture == "estuary_icon" && rules.base_prices.at("cloth") == 3,
				"Modifier picture or base price not read");
			expect(parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = pane mercator_collapsed = yes } windowType = { name = open } }", "collapsed-ui"))
				.widgets[1].start_collapsed, "mercator_collapsed not parsed");
			expect(rules.country_base_values.size() == 1 && rules.country_base_values.at("governing_capacity") == 200,
				"Country base values not read from the base_values static modifier");
			expect(preview_define("\tMAX_GARRISON = 9,\n\tGARRISON_SIZE = 1000, -- per fort level\n", "GARRISON_SIZE") == 1000 &&
				preview_define("NOT_GARRISON_SIZE = 5", "GARRISON_SIZE", -1) == -1, "Define lookup matched the wrong name");
		}
		{
			// Technology levels: year and top-level numeric modifiers only (institution blocks and unlocks skipped).
			const auto techs = read_preview_technologies(mercator::eu4::script::parse(
				"monarch_power = ADM ahead_of_time = { production_efficiency = 0.2 } "
				"technology = { year = 1350 feudal_monarchy = yes } "
				"technology = { year = 1440 expects_institution = { feudalism = 0.5 } production_efficiency = 0.02 } "
				"technology = { year = 1466 allowed_idea_groups = 1 production_efficiency = 0.02 }", "adm"));
			expect(techs.size() == 3 && techs[1].year == 1440 && techs[0].modifiers.empty() && techs[1].modifiers.size() == 1,
				"Technology levels read the wrong year, unlock or institution entries");
			expect(std::abs(preview_technology_total(techs, 1, "production_efficiency") - 0.02) < 1e-9 &&
				std::abs(preview_technology_total(techs, 2, "production_efficiency") - 0.04) < 1e-9 &&
				preview_technology_total(techs, 9, "allowed_idea_groups") == 1, "Technology bonuses are not cumulative");
			// National idea groups: tag-only trigger, traditions, ideas in order, ambition.
			std::unordered_map<std::string, preview_idea_group> groups;
			read_preview_idea_groups(mercator::eu4::script::parse(
				"ENG_ideas = { start = { infantry_power = 0.10 global_unrest = -1 } bonus = { naval_morale = 0.1 } "
				"trigger = { tag = ENG } free = yes royal_navy = { navy_tradition = 0.25 } eltham_ordinance = { production_efficiency = 0.1 } "
				"ai_will_do = { factor = 1 } } "
				"shared_ideas = { trigger = { tag = FRA primary_culture = x } start = { prestige = 1 } } "
				"FRA_ideas = { trigger = { tag = FRA is_revolutionary = no is_revolution_target = no } start = { prestige = 1 } } "
				"FRA_ideas_2 = { trigger = { tag = FRA OR = { is_revolution_target = yes } } }", "ideas"), groups);
			expect(groups.size() == 2 && groups.contains("ENG") && groups.at("FRA").key == "FRA_ideas",
				"National ideas must be the tag's groups valid at a scenario start");
			auto const& english = groups.at("ENG");
			expect(english.key == "ENG_ideas" && english.traditions.size() == 2 && english.ambition.size() == 1 &&
				english.ideas.size() == 2 && english.ideas[0].first == "royal_navy" && english.ideas[1].first == "eltham_ordinance",
				"Idea group traditions, ideas or ambition read incorrectly");
			expect(preview_modifier_value_text("infantry_power", 0.1) == "+10%" &&
				preview_modifier_value_text("global_unrest", -1) == "-1" &&
				preview_modifier_value_text("navy_tradition", 0.25) == "+0.25" &&
				preview_modifier_value_text("development_cost", -0.05) == "-5%" &&
				preview_modifier_value_text("yearly_corruption", -0.05) == "-0.05", "Modifier values formatted incorrectly");
			// FUN_1408e6c70's whole-number modifiers (the reform view's "+50" governing capacity) and the two-decimal rest.
			expect(preview_tradition_value_text("governing_capacity", 50) == "+50" &&
				preview_tradition_value_text("relation_with_heretics", -20) == "-20" &&
				preview_tradition_value_text("legitimacy", 0.5) == "+0.50", "Whole-number modifier values formatted incorrectly");
			// eu4.exe's registered flags (eu4_modifier_flags): percent and the good side, with the old guess only as fallback.
			expect(preview_tradition_value_text("global_tax_modifier", 1.0) == "+100.0%" &&
				preview_tradition_value_text("max_absolutism", -30) == "-30.00" &&
				std::string_view(preview_modifier_colour("technology_cost", 0.1)) == "\u00a7R" &&
				std::string_view(preview_modifier_colour("legitimacy", 0.5)) == "\u00a7G" &&
				std::string_view(preview_modifier_colour("global_unrest", -1)) == "\u00a7G" &&
				std::string_view(preview_modifier_colour("monthly_piety", 0.01)) == "\u00a7Y",
				"Modifier display flags not applied");
			// FUN_1408e6c70's special cases: digits cut, not rounded, except the +-5 two-decimal branches.
			expect(preview_tradition_value_text("local_has_tercio", 1).empty() &&
				preview_tradition_value_text("yearly_innovativeness", 0.125) == "+0.125" &&
				preview_tradition_value_text("yearly_innovativeness", 1.255) == "+1.25" &&
				preview_tradition_value_text("local_autonomy", 0.025) == "+0.025" &&
				preview_tradition_value_text("global_autonomy", -0.05) == "-0.05" &&
				preview_tradition_value_text("army_tradition", 0.505) == "+0.51" &&
				preview_tradition_value_text("tax_income", 1.5) == "+1.50\xc2\xa4" &&
				preview_tradition_value_text("global_manpower", 1.5) == "+1500" &&
				preview_tradition_value_text("global_sailors", 250.9) == "+250" &&
				preview_tradition_value_text("reduced_liberty_desire", 10) == "+10.0%" &&
				preview_tradition_value_text("monthly_piety", 0.005) == "+0.5" &&
				preview_tradition_value_text("global_tax_modifier", 0.1234) == "+12.3%",
				"Modifier value special cases formatted incorrectly");
			expect(preview_modifier_name_keys("global_unrest")[0] == "MODIFIER_GLOBAL_UNREST", "Modifier name key order changed");
			const auto country_history = historical_country_record(mercator::eu4::script::parse(
				"government = monarchy add_government_reform = feudalism_reform add_accepted_culture = gascon "
				"1400.1.1 = { add_accepted_culture = occitain } 1450.1.1 = { remove_accepted_culture = gascon } "
				"1500.1.1 = { government = republic add_government_reform = merchants_reform }", "country"), 14441111);
			expect(country_history.reforms == std::vector<std::string>{"feudalism_reform"} &&
				country_history.accepted_cultures == std::vector<std::string>{"gascon", "occitain"},
				"Country history reforms or accepted cultures replayed incorrectly");
			// Event targets in country history run with its effects, dated ones up to the start (Anbennar's R51
			// raj_raja_global_target at 1444.1.1), before on_startup.
			const auto targets_doc = mercator::eu4::script::parse(
				"1444.1.1 = { save_global_event_target_as = raja_target } 1500.1.1 = { save_global_event_target_as = later_target }", "targets");
			const auto country_targets = historical_country_record(targets_doc, 14441111);
			expect(country_targets.effects.size() == 1 && targets_doc.nodes[country_targets.effects[0]].value == "raja_target",
				"Country history event targets are not run as start effects");
			std::vector<preview_subject_relation> subjects;
			read_preview_subject_relations(mercator::eu4::script::parse(
				"dependency = { subject_type = appanage first = FRA second = ORL start_date = 1444.1.1 end_date = 1532.8.3 } "
				"dependency = { first = FRA second = BRI start_date = 1450.1.1 } "
				"union = { first = POL second = LIT start_date = 1386.2.2 end_date = 1444.11.11 } "
				"alliance = { first = FRA second = SCO start_date = 1400.1.1 }", "diplomacy"), 14441111, subjects);
			expect(subjects.size() == 1 && subjects[0].subject == "ORL" && subjects[0].type == "appanage" &&
				preview_history_date("1444.11.11") == 14441111 && preview_history_date("1444.13.1") == 0,
				"Subjects at the start date read incorrectly");
			expect(preview_script_text("Link\xf6ping") == L"Link\u00f6ping" && preview_script_text("K\xc3\xb6ln") == L"K\u00f6ln" &&
				preview_script_text("Fran\xe7ois \x96 \x80") == L"Fran\u00e7ois \u2013 \u20ac" && preview_script_text("plain") == L"plain",
				"Script text not decoded as UTF-8 or Windows-1252");
			expect(preview_age_at("1403.2.22", 14441111) == 41 && preview_age_at("1423.12.1", 14441111) == 20 &&
				preview_age_at("1444.11.11", 14441111) == 0 && preview_age_at("", 14441111) == -1 && preview_age_at("1403.x", 14441111) == -1,
				"Ages at the start date computed incorrectly");
			std::unordered_map<std::string, preview_religion> religions;
			read_preview_religions(mercator::eu4::script::parse(
				"christian = { defender_of_faith = yes crusade_name = CRUSADE "
				"catholic = { color = { 0.8 0.8 0 } icon = 1 country = { tolerance_own = 1 global_heathen_missionary_strength = 0.01 } "
				"heretic = { BOGOMILIST } } "
				"harmonized_modifier = harmonized_christian }", "religions"), religions);
			expect(religions.size() == 1 && religions.at("catholic").group == "christian" &&
				preview_modifier_sum(religions.at("catholic").country, "tolerance_own") == 1,
				"Religions or their country modifiers read incorrectly");
			// Mission series: potentials decided at a start date; undecidable ones are skipped; valid series stack per slot.
			std::vector<preview_mission_series> series;
			read_preview_mission_series(mercator::eu4::script::parse(
				"old_fra = { slot = 1 generic = no potential = { tag = FRA NOT = { has_dlc = \"Domination\" } } "
				"a = { icon = mission_a } b = { icon = mission_b position = 3 required_missions = { a } } c = { icon = mission_c } } "
				"dom_fra = { slot = 1 generic = no potential = { tag = FRA has_dlc = \"Domination\" NOT = { has_country_flag = x } "
				"NOT = { map_setup = map_setup_random } } d = { icon = mission_d } } "
				"dom_fra_next = { slot = 1 generic = no potential = { tag = FRA has_dlc = \"Domination\" } e = { icon = mission_e position = 2 } } "
				"vague = { slot = 2 generic = no potential = { tag = FRA culture_group = french } f = { icon = mission_f } } "
				"generic_one = { slot = 1 generic = yes potential = { always = yes } g = { icon = mission_g } } "
				"generic_two = { slot = 2 generic = yes potential = { always = yes } h = { icon = mission_h } }", "missions"), series);
			expect(series.size() == 6 && series[0].missions[1].position == 3 && series[0].missions[2].position == 4 &&
				series[0].missions[1].required == std::vector<std::string>{"a"}, "Mission rows or prerequisites read incorrectly");
			const std::vector<std::string> with_domination{"Domination"};
			const auto chosen = preview_select_missions(series, "FRA", with_domination);
			expect(chosen[0].size() == 2 && chosen[0][0]->key == "dom_fra" && chosen[0][1]->key == "dom_fra_next" &&
				chosen[1].size() == 1 && chosen[1][0]->key == "generic_two" && chosen[2].empty(),
				"Mission series selection ignored DLC, stacking, undecidable potentials or the generic fallback");
			// Arrows: straight down, across two slots one tier down, and down a column skipping a tier.
			std::vector<std::array<uint16_t, 5>> arrows;
			preview_add_mission_arrow(arrows, 1, 1, 2, 1);
			preview_add_mission_arrow(arrows, 1, 2, 2, 4);
			preview_add_mission_arrow(arrows, 1, 5, 3, 5);
			preview_add_mission_arrow(arrows, 2, 1, 1, 2);
			expect(arrows.size() == 3 && (arrows[0][0] & (mission_arrow_top | mission_arrow_end_center)) == (mission_arrow_top | mission_arrow_end_center) &&
				(arrows[0][1] & mission_arrow_out_right) && (arrows[0][2] & mission_arrow_skip_slot) &&
				(arrows[0][3] & mission_arrow_in_left) && (arrows[0][3] & mission_arrow_end_left) &&
				(arrows[0][4] & mission_arrow_skip_tier) && (arrows[1][4] & mission_arrow_end_center) && !(arrows[1][4] & mission_arrow_top),
				"Mission arrow pieces placed incorrectly");
			// Country facts and the capital's location decide regional series; unknown facts still refuse to guess.
			std::vector<preview_mission_series> regional;
			read_preview_mission_series(mercator::eu4::script::parse(
				"euro = { slot = 1 generic = no potential = { culture_group = french capital_scope = { continent = europe } "
				"NOT = { was_tag = BUR } is_random_new_world = no } a = { icon = mission_a } } "
				"asia = { slot = 2 generic = no potential = { capital_scope = { OR = { region = india_region superregion = india_superregion } } } "
				"b = { icon = mission_b } } "
				"hre = { slot = 3 generic = no potential = { is_part_of_hre = yes } c = { icon = mission_c } }", "regional"), regional);
			preview_start_context frank{"FRA", &with_domination};
			frank.facts = {{"culture_group", "french"}, {"primary_culture", "cosmopolitan_french"}};
			frank.capital = {{"continent", "europe"}, {"region", "france_region"}, {"superregion", "europe_superregion"}};
			const std::vector<std::string> frank_reforms{"feudal_france_reform"};
			frank.reforms = &frank_reforms;
			const auto picked = preview_select_missions(regional, frank);
			expect(picked[0].size() == 1 && picked[1].empty() && picked[2].empty(),
				"Country facts, capital scope or unknown conditions evaluated incorrectly");
			// Estates: attributes from starting reforms, nomads, and start-date estate state.
			std::vector<preview_estate> estate_list;
			read_preview_estates(mercator::eu4::script::parse(
				"estate_nobles = { icon = 2 trigger = { NOT = { has_government_attribute = disables_estate_nobles } "
				"NOT = { has_disabled_estate = { estate = estate_nobles } } } } "
				"estate_nomadic_tribes = { icon = 5 trigger = { is_nomad = yes } } "
				"estate_cossacks = { icon = 4 trigger = { has_unlocked_estate = { estate = estate_cossacks } } } "
				"estate_special = { icon = 1 trigger = { always = yes } } "
				"estate_burghers = { icon = 3 trigger = { if = { limit = { religion = catholic } NOT = { has_estate = estate_jains } } } }",
				"estates"), estate_list);
			const std::vector<std::string> no_attributes;
			frank.attributes = &no_attributes;
			frank.nomad = false;
			const std::vector<std::string> estates_present{}, estates_absent{"estate_jains"};
			frank.estates_present = &estates_present;
			frank.estates_absent = &estates_absent;
			frank.facts["religion"] = "catholic";
			expect(preview_evaluate_start_condition(estate_list[3].trigger, frank) == std::optional<bool>(true),
				"if/limit or has_estate evaluated incorrectly");
			frank.estates_absent = nullptr;
			expect(!preview_evaluate_start_condition(estate_list[3].trigger, frank), "Undecided has_estate should stay undecided");
			expect(estate_list.size() == 4 && estate_list[0].icon == 2 &&
				preview_evaluate_start_condition(estate_list[0].trigger, frank) == std::optional<bool>(true) &&
				preview_evaluate_start_condition(estate_list[1].trigger, frank) == std::optional<bool>(false) &&
				preview_evaluate_start_condition(estate_list[2].trigger, frank) == std::optional<bool>(false),
				"Estate triggers evaluated incorrectly");
			// History flags and modifiers (a mod's estate unlocked by add_country_modifier in the country history).
			{
				std::vector<preview_estate> modded;
				read_preview_estates(mercator::eu4::script::parse(
					"estate_tribes = { icon = 5 trigger = { OR = { has_country_modifier = enable_tribes has_country_flag = tribes_flag } } }", "estates"), modded);
				auto ctx = frank;
				ctx.country_flags = nullptr; ctx.country_modifiers = nullptr;
				expect(!preview_evaluate_start_condition(modded[0].trigger, ctx), "without the history a country modifier stays undecided");
				const std::vector<std::string> none, modifier{"enable_tribes"}, flag{"tribes_flag"};
				ctx.country_flags = &none; ctx.country_modifiers = &none;
				expect(preview_evaluate_start_condition(modded[0].trigger, ctx) == std::optional<bool>(false), "no history flag or modifier: the estate is absent");
				ctx.country_modifiers = &modifier;
				expect(preview_evaluate_start_condition(modded[0].trigger, ctx) == std::optional<bool>(true), "a history country modifier enables the estate");
				ctx.country_modifiers = &none; ctx.country_flags = &flag;
				expect(preview_evaluate_start_condition(modded[0].trigger, ctx) == std::optional<bool>(true), "a history country flag enables the estate");
			}
			const auto without = preview_select_missions(series, "FRA", {});
			expect(without[0].size() == 1 && without[0][0]->key == "old_fra", "Mission series selection ignored a missing DLC");
			// Generic series: the last loaded first, and only outside the span of rows already filled; a scripted trigger
			// (a mod's common/scripted_triggers) decides a potential through its body.
			std::vector<preview_mission_series> layered;
			read_preview_mission_series(mercator::eu4::script::parse(
				"base_military = { slot = 2 generic = yes potential = { always = yes } a = { icon = x } b = { icon = x } c = { icon = x } } "
				"own_low = { slot = 1 generic = no potential = { tag = AAA } a1 = { icon = x position = 1 } a4 = { icon = x position = 4 } } "
				"own_high = { slot = 1 generic = no potential = { tag = AAA } a6 = { icon = x position = 6 } } "
				"row_five = { slot = 1 generic = yes potential = { always = yes } r5 = { icon = x position = 5 } } "
				"regional = { slot = 2 generic = yes potential = { is_native_trigger = yes } n1 = { icon = x position = 1 } }", "layered"), layered);
			preview_start_context native{"AAA", &with_domination};
			const auto scripted_doc = mercator::eu4::script::parse("is_native_trigger = { tag = AAA } ", "scripted");
			std::unordered_map<std::string, preview_start_condition> scripted;
			scripted.emplace("is_native_trigger", read_preview_start_condition(scripted_doc, scripted_doc.nodes[0].first_child));
			auto unresolved = preview_select_missions(layered, native);
			expect(unresolved[1].size() == 1 && unresolved[1][0]->key == "base_military" && unresolved[0].size() == 2,
				"An unknown scripted trigger should leave its series out, and a generic series inside the own rows' span stay out");
			native.scripted = &scripted;
			auto resolved = preview_select_missions(layered, native);
			expect(resolved[1].size() == 1 && resolved[1][0]->key == "regional",
				"A later generic series should take its slot before 00_Generic's, through a scripted trigger in its potential");
			scripted.clear();
			const auto overridden_doc = mercator::eu4::script::parse("is_native_trigger = { tag = BBB } ", "scripted-mod");
			scripted.emplace("is_native_trigger", read_preview_start_condition(overridden_doc, overridden_doc.nodes[0].first_child));
			resolved = preview_select_missions(layered, native);
			expect(resolved[1].size() == 1 && resolved[1][0]->key == "base_military", "A modded scripted trigger should change the mission series");
		}
		{
			// Flow containers pack visible children; hidden children take no room.
			const auto flowing = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = host size = { x = 200 y = 40 } "
				"containerWindowType = { name = row size = { x = 100 y = 30 } mercator_flow = left mercator_flow_spacing = 2 "
				"iconType = { name = a size = { x = 20 y = 30 } } iconType = { name = b size = { x = 20 y = 30 } } "
				"iconType = { name = c size = { x = 20 y = 30 } } } "
				"containerWindowType = { name = tail position = { x = 0 y = 0 } size = { x = 100 y = 30 } mercator_flow = right "
				"iconType = { name = d size = { x = 25 y = 30 } mercator_country_binding = province_core_1 "
				"mercator_enabled_when = \"!simulation_available&province_land\" } } } }", "flow-ui"));
			const auto host = flowing.find(0, "host"), row = flowing.find(host, "row"), tail = flowing.find(host, "tail");
			const auto a = flowing.find(row, "a"), b = flowing.find(row, "b"), c = flowing.find(row, "c"), dd = flowing.find(tail, "d");
			expect(flowing.widgets[row].flow == 1 && flowing.widgets[row].flow_spacing == 2 && flowing.widgets[tail].flow == 2 &&
				flowing.widgets[dd].country_binding == "province_core_1" &&
				flowing.widgets[dd].enabled_condition == "!simulation_available&province_land", "Flow or binding attributes not parsed");
			const ui::layout_rect screen{0, 0, 200, 40};
			std::vector<ui::layout_item> placed;
			ui::layout_subtree(std::span<const preview_widget>(flowing.widgets), host, ui::layout_item{screen, screen}, 1.f, placed,
				[&](size_t i, ui::layout_item) {
					auto const& w = flowing.widgets[i];
					return ui::widget_metrics{w.width, w.height, 0, i != b};
				});
			expect(placed[a - host].bounds.left == 0 && placed[c - host].bounds.left == 22 && !placed[b - host].visible,
				"Left flow did not skip the hidden child");
			expect(placed[dd - host].bounds.left == 75, "Right flow did not pack from the right edge");
			const auto column = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = list size = { x = 100 y = 100 } mercator_flow = down "
				"iconType = { name = r1 size = { x = 100 y = 18 } } iconType = { name = r2 size = { x = 100 y = 18 } } "
				"iconType = { name = r3 size = { x = 100 y = 18 } } } }", "column-ui"));
			const auto list = column.find(0, "list"), r1 = column.find(list, "r1"), r2 = column.find(list, "r2"),
				r3 = column.find(list, "r3");
			std::vector<ui::layout_item> rows;
			const ui::layout_rect area{0, 0, 100, 100};
			ui::layout_subtree(std::span<const preview_widget>(column.widgets), list, ui::layout_item{area, area}, 1.f, rows,
				[&](size_t i, ui::layout_item) {
					auto const& w = column.widgets[i];
					return ui::widget_metrics{w.width, w.height, 0, i != r2};
				});
			const auto repeated = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = host listBoxType = { name = nations size = { x = 250 y = 280 } "
				"mercator_repeat = countries containerWindowType = { name = row size = { x = 250 y = 26 } "
				"guiButtonType = { name = pick mercator_action = country mercator_argument = row } } } } }", "repeat-ui"));
			const auto nations = repeated.find(repeated.find(0, "host"), "nations");
			expect(repeated.widgets[nations].repeat == "countries" && repeated.widgets[nations].kind == preview_widget_kind::list &&
				repeated.widgets[repeated.find(nations, "pick")].argument == "row", "Repeated list template not parsed");
			// Numeric arguments reach the command (the state tab sends 1, research_tech 1-3); others send 0.
			expect(preview_ui_command_argument("1") == 1 && preview_ui_command_argument("8") == 8 &&
				preview_ui_command_argument("row") == 0 && preview_ui_command_argument("") == 0 &&
				preview_ui_command_argument("-1") == 0 && preview_ui_command_argument("ledger") == 0, "Widget command arguments not read");
			expect(column.widgets[list].flow == 3 && rows[r1 - list].bounds.top == 0 && rows[r3 - list].bounds.top == 18,
				"Downward flow did not stack visible rows");
			const auto shields = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = bar iconType = { name = age spriteType = GFX_icon_age_s "
				"mercator_frame_binding = current_age_index } iconType = { name = shield mercator_style = masked_shield "
				"mercator_shield = GFX_shield_fancy } } }", "topbar-ui"));
			const auto bar = shields.find(0, "bar");
			const auto& age = shields.widgets[shields.find(bar, "age")];
			const auto& shield = shields.widgets[shields.find(bar, "shield")];
			expect(age.frame_binding == "current_age_index" && shield.style == "masked_shield" &&
				shield.shield == "GFX_shield_fancy", "Frame binding or masked shield not parsed");
			expect(preview_current_age({{"discovery", 1400}, {"reformation", 1530}, {"absolutism", 1620}}, 1444) == 1 &&
				preview_current_age({{"discovery", 1400}, {"reformation", 1530}}, 1530) == 2 &&
				preview_current_age({{"discovery", 1400}}, 1300) == 0, "Current age chose the wrong age for the year");
		}
		const auto bound = ui::expand_bindings(std::wstring_view(L"Religion: {religion} {missing} {"),
			[](std::wstring_view key) -> std::optional<std::wstring_view> {
				if(key == L"religion") return std::wstring_view(L"Catholic");
				return std::nullopt;
			});
		expect(bound == L"Religion: Catholic {missing} {", "Tooltip binding expansion failed");
		{
			const auto atom = [](std::string_view name) { return name == "land" || name == "capital"; };
			expect(ui::evaluate_condition("", atom) && ui::evaluate_condition("land&capital", atom) &&
				!ui::evaluate_condition("land&!capital", atom) && ui::evaluate_condition("!sea&land", atom) &&
				!ui::evaluate_condition("sea", atom) && ui::evaluate_condition("!!land", atom),
				"Condition conjunction or negation evaluated incorrectly");
		}
		std::ifstream metrics(root / "Synthetic.fnt");
		ui::bitmap_font_metrics font;
		expect(font.load(metrics, 32, 32) && font.measure(L"AB") == 13 && font.measure(L"Z") < 0,
			"Bitmap font advances, kerning, or missing-glyph behavior failed");
		{
			// Installed-font text: Windows-1252 punctuation, EU4-style ellipsis and word wrapping.
			ui::bitmap_font_metrics words;
			words.line_height = 10;
			words.kerning.assign(256 * 256, 0);
			for(const unsigned c : {unsigned(' '), unsigned('a'), unsigned('b'), unsigned('.'), 0x92u}) words.glyphs[c] = {0, 0, 1, 1, 0, 0, 5};
			expect(words.measure(L"a\u2019b") == 15 && words.measure(L"a\u4e2d") < 0, "Windows-1252 glyph mapping failed");
			// EU4's cut (FUN_14159ec30): " ..." after the text up to the oldest of the last four characters before the overflow.
			expect(words.fit(L"ab", 10) == std::optional<std::wstring>(L"ab") && words.fit(L"ababab", 25) == std::optional<std::wstring>(L"a ...") &&
				words.fit(L"abababab", 35) == std::optional<std::wstring>(L"aba ...") && words.fit(L"abab", 18) == std::optional<std::wstring>(L"") &&
				!words.fit(L"z", 50), "Ellipsis fitting failed");
			// EU4 measures a word with the space after it and keeps that space on a broken line: "ab ab " is 30 wide.
			const auto lines = words.wrap(L"ab ab ab\r\nab", 30);
			// The last word has no space, so a line exactly at the limit stays ("Retake Gascony" at maxWidth 90) while
			// the same width followed by another word breaks (FULL_UNITY in the religion view).
			const auto exact = words.wrap(L"ab ab", 25);
			const auto broken = words.wrap(L"ab ab ab", 29);
			expect(lines && lines->size() == 3 && (*lines)[0] == L"ab ab " && (*lines)[1] == L"ab" && (*lines)[2] == L"ab" &&
				exact && exact->size() == 1 && broken && broken->size() == 2 && (*broken)[0] == L"ab " && (*broken)[1] == L"ab ab" &&
				words.wrap(L"aaaaaaaa", 20)->size() == 2 && !words.wrap(L"ab z", 50), "Word wrapping failed");
		}
		std::cout << "Synthetic external layouts, layering, bindings, input, scrolling, atlas, bitmap font, "
			"subtree scale, fitting, fit margins, sprite regions, data-named sprites, translucent fills, responsive panes, "
			"flow lists, country shields, enabled states, text styling, tooltip bindings, province history replay "
			"and installed fort, slot, price and define rules passed\n";
		return 0;
	} catch(std::exception const& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
